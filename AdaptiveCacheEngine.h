#pragma once
#include "ICachePolicy.h"
#include "LRUCache.h"
#include "LFUCache.h"
#include "FIFOCache.h"
#include "WorkloadStats.h"
#include <memory>
#include <iostream>
#include <vector>

enum class PolicyType { LRU, LFU, FIFO };

inline std::string policyName(PolicyType p) {
    switch (p) {
        case PolicyType::LRU:  return "LRU";
        case PolicyType::LFU:  return "LFU";
        case PolicyType::FIFO: return "FIFO";
    }
    return "?";
}

// AdaptiveCacheEngine owns one active policy at a time and can migrate all
// entries to a different policy when workload characteristics shift enough.
//
// Selection heuristic (see WorkloadStats):
//   - High frequencySkewScore  -> a few hot keys dominate       -> LFU
//   - High recencyLocalityScore -> recently used keys reused soon -> LRU
//   - High uniformityScore (near-random / scan-like access)     -> FIFO
//
// Re-evaluation happens every `evalInterval_` accesses so switching doesn't
// thrash on every single request.
template <typename K, typename V>
class AdaptiveCacheEngine {
public:
    AdaptiveCacheEngine(size_t capacity, size_t evalInterval = 500, size_t statsWindow = 1000)
        : capacity_(capacity),
          evalInterval_(evalInterval),
          stats_(statsWindow),
          activePolicy_(PolicyType::LRU),
          policy_(std::make_unique<LRUCache<K, V>>(capacity)) {}

    void put(const K& key, const V& value) {
        size_t evictionsBefore = policy_->evictionCount();
        policy_->put(key, value);
        totalEvictions_ += (policy_->evictionCount() - evictionsBefore);
        recordAndMaybeAdapt(key);
    }

    std::optional<V> get(const K& key) {
        auto result = policy_->get(key);
        if (result.has_value()) ++totalHits_;
        else ++totalMisses_;
        recordAndMaybeAdapt(key);
        return result;
    }

    bool contains(const K& key) const { return policy_->contains(key); }
    size_t size() const { return policy_->size(); }
    size_t capacity() const { return capacity_; }

    PolicyType activePolicy() const { return activePolicy_; }
    std::string activePolicyName() const { return policy_->name(); }

    // Cumulative stats tracked at the engine level so they survive policy
    // switches (the underlying policy object is replaced on switch, and its
    // own counters reset to zero -- these engine-level counters do not).
    size_t hitCount() const { return totalHits_; }
    size_t missCount() const { return totalMisses_; }
    size_t evictionCount() const { return totalEvictions_; }

    double hitRate() const {
        size_t h = hitCount(), m = missCount();
        return (h + m == 0) ? 0.0 : static_cast<double>(h) / (h + m);
    }

    size_t switchCount() const { return switchCount_; }

    // Force a specific policy (also used internally when adapting).
    void forcePolicy(PolicyType type, bool verbose = false) {
        if (type == activePolicy_) return;

        auto newPolicy = createPolicy(type);
        migrateEntries(*policy_, *newPolicy);
        // Migration puts can trigger internal evictions on the new policy
        // object (e.g. if capacity ordering differs); those are migration
        // artifacts, not real workload evictions, so reset local counters.
        newPolicy->resetStats();

        if (verbose) {
            std::cout << "[AdaptiveCacheEngine] Switching policy: "
                      << policyName(activePolicy_) << " -> " << policyName(type)
                      << " (skew=" << lastSkew_ << ", recency=" << lastRecency_
                      << ", uniformity=" << lastUniformity_ << ")\n";
        }

        policy_ = std::move(newPolicy);
        activePolicy_ = type;
        ++switchCount_;
    }

    void setVerbose(bool v) { verbose_ = v; }

private:
    std::unique_ptr<ICachePolicy<K, V>> createPolicy(PolicyType type) {
        switch (type) {
            case PolicyType::LRU:  return std::make_unique<LRUCache<K, V>>(capacity_);
            case PolicyType::LFU:  return std::make_unique<LFUCache<K, V>>(capacity_);
            case PolicyType::FIFO: return std::make_unique<FIFOCache<K, V>>(capacity_);
        }
        return std::make_unique<LRUCache<K, V>>(capacity_);
    }

    // Best-effort migration: we don't have direct iteration on ICachePolicy
    // (kept minimal by design), so we track keys separately for migration.
    // Simpler approach used here: since our policies don't expose iteration,
    // we keep a shadow key list at the engine level for migration purposes.
    void migrateEntries(const ICachePolicy<K, V>& from, ICachePolicy<K, V>& to) {
        // peek() is read-only: it does not alter recency/frequency ordering
        // or hit/miss counters on `from`, and `to.put()` stats are local to
        // the (soon-to-be-discarded) fresh policy object, so migration is
        // invisible to both the engine's cumulative stats and to `from`.
        for (const auto& key : recentKeysOrder_) {
            auto val = from.peek(key);
            if (val.has_value()) {
                to.put(key, *val);
            }
        }
    }

    void recordAndMaybeAdapt(const K& key) {
        stats_.recordAccess(key, ++timestamp_);
        trackKeyForMigration(key);

        if (timestamp_ % evalInterval_ == 0 && stats_.windowLength() >= evalInterval_ / 2) {
            evaluateAndAdapt();
        }
    }

    void trackKeyForMigration(const K& key) {
        recentKeysOrder_.push_back(key);
        // Bound the shadow list so migration cost stays reasonable;
        // capacity_ * small factor is enough since the underlying cache
        // itself only ever holds `capacity_` live entries.
        size_t maxTrack = capacity_ * 8 + 64;
        if (recentKeysOrder_.size() > maxTrack) {
            recentKeysOrder_.erase(recentKeysOrder_.begin(),
                                    recentKeysOrder_.begin() + (recentKeysOrder_.size() - maxTrack));
        }
    }

    void evaluateAndAdapt() {
        double skew = stats_.frequencySkewScore();
        double recency = stats_.recencyLocalityScore();
        double uniformity = stats_.uniformityScore();
        lastSkew_ = skew;
        lastRecency_ = recency;
        lastUniformity_ = uniformity;

        PolicyType best = decidePolicy(skew, recency, uniformity);
        if (best != activePolicy_) {
            forcePolicy(best, verbose_);
        }
    }

    static PolicyType decidePolicy(double skew, double recency, double uniformity) {
        // Simple rule-based decision. Thresholds tuned for demo workloads;
        // in a production system these would be calibrated against real traces.
        if (uniformity > 0.8) {
            // Almost every access is to a distinct key: recency/frequency
            // tracking overhead buys nothing -> cheapest policy wins.
            return PolicyType::FIFO;
        }
        if (skew > recency && skew > 0.6) {
            return PolicyType::LFU;
        }
        if (recency >= skew && recency > 0.2) {
            return PolicyType::LRU;
        }
        // Fallback: mild/ambiguous signal, prefer LRU as a safe general default.
        return PolicyType::LRU;
    }

    size_t capacity_;
    size_t evalInterval_;
    size_t timestamp_ = 0;
    size_t switchCount_ = 0;
    bool verbose_ = false;

    WorkloadStats<K> stats_;
    PolicyType activePolicy_;
    std::unique_ptr<ICachePolicy<K, V>> policy_;

    // Shadow ordering of recently seen keys, used only to drive migration
    // when switching underlying policy implementations.
    std::vector<K> recentKeysOrder_;

    double lastSkew_ = 0.0, lastRecency_ = 0.0, lastUniformity_ = 0.0;

    size_t totalHits_ = 0, totalMisses_ = 0, totalEvictions_ = 0;
};
