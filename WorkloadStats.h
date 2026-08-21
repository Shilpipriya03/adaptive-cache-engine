#pragma once
#include <unordered_map>
#include <deque>
#include <cstddef>
#include <cmath>

// Tracks recent access-frequency and recency statistics for a sliding window
// of accesses, independent of whatever cache policy is currently active.
// This is what the AdaptiveCacheEngine consults to decide which policy fits
// the current workload best.
template <typename K>
class WorkloadStats {
public:
    explicit WorkloadStats(size_t windowSize = 1000) : windowSize_(windowSize) {}

    void recordAccess(const K& key, size_t timestamp) {
        window_.push_back(key);
        freqCount_[key]++;
        lastSeen_[key] = timestamp;

        if (window_.size() > windowSize_) {
            const K& old = window_.front();
            auto it = freqCount_.find(old);
            if (it != freqCount_.end()) {
                if (--(it->second) == 0) freqCount_.erase(it);
            }
            window_.pop_front();
        }
    }

    // Fraction of accesses in the window that are repeats of a key already
    // seen in the window (a proxy for "temporal locality" — high value means
    // recently-used items get reused soon, which favors LRU).
    double recencyLocalityScore() const {
        if (window_.empty()) return 0.0;
        size_t repeats = 0;
        for (const auto& [k, c] : freqCount_) {
            if (c > 1) repeats += (c - 1);
        }
        return static_cast<double>(repeats) / window_.size();
    }

    // Skewness of access frequency distribution: high value means a small
    // number of "hot" keys dominate accesses, which favors LFU.
    double frequencySkewScore() const {
        if (freqCount_.empty()) return 0.0;
        size_t total = window_.size();
        size_t distinctKeys = freqCount_.size();
        double uniform = static_cast<double>(total) / distinctKeys;

        double variance = 0.0;
        for (const auto& [k, c] : freqCount_) {
            double diff = static_cast<double>(c) - uniform;
            variance += diff * diff;
        }
        variance /= distinctKeys;
        double stddev = std::sqrt(variance);

        // Normalize roughly into [0, 1]; higher = more skewed / hot-key heavy.
        return stddev / (uniform + 1e-9);
    }

    // Fraction of distinct keys relative to window size: high value means
    // access pattern is closer to uniform/random scan, which favors FIFO
    // (cheap bookkeeping, since recency/frequency ordering buys little).
    double uniformityScore() const {
        if (window_.empty()) return 0.0;
        return static_cast<double>(freqCount_.size()) / window_.size();
    }

    size_t distinctKeyCount() const { return freqCount_.size(); }
    size_t windowLength() const { return window_.size(); }

    void reset() {
        window_.clear();
        freqCount_.clear();
        lastSeen_.clear();
    }

private:
    size_t windowSize_;
    std::deque<K> window_;
    std::unordered_map<K, size_t> freqCount_;
    std::unordered_map<K, size_t> lastSeen_;
};
