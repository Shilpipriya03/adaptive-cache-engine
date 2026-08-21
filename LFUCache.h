#pragma once
#include "ICachePolicy.h"
#include <unordered_map>
#include <list>
#include <climits>

// Least Frequently Used cache, O(1) get/put using the classic
// "frequency bucket" technique (as used in LeetCode 460 / real-world LFU caches):
//
//  - freqList_[f] holds a doubly linked list of all keys currently at frequency f.
//  - keyNode_[key] gives O(1) access to a key's node (value + freq + list position).
//  - minFreq_ tracks the smallest frequency currently in use, so eviction is O(1):
//    always pop_back() from freqList_[minFreq_].
template <typename K, typename V>
class LFUCache : public ICachePolicy<K, V> {
public:
    explicit LFUCache(size_t capacity) : capacity_(capacity) {}

    void put(const K& key, const V& value) override {
        if (capacity_ == 0) return;

        auto it = keyNode_.find(key);
        if (it != keyNode_.end()) {
            // Update value and bump frequency.
            it->second->value = value;
            touch(it->second);
            return;
        }

        if (keyNode_.size() >= capacity_) {
            evictOne();
        }

        // New key starts at frequency 1.
        freqList_[1].push_front(Node{key, value, 1});
        keyNode_[key] = freqList_[1].begin();
        minFreq_ = 1;
    }

    std::optional<V> get(const K& key) override {
        auto it = keyNode_.find(key);
        if (it == keyNode_.end()) {
            ++misses_;
            return std::nullopt;
        }
        ++hits_;
        V value = it->second->value;
        touch(it->second);
        return value;
    }

    std::optional<V> peek(const K& key) const override {
        auto it = keyNode_.find(key);
        if (it == keyNode_.end()) return std::nullopt;
        return it->second->value;
    }

    bool erase(const K& key) override {
        auto it = keyNode_.find(key);
        if (it == keyNode_.end()) return false;
        int f = it->second->freq;
        freqList_[f].erase(it->second);
        if (freqList_[f].empty()) {
            freqList_.erase(f);
            if (minFreq_ == f) {
                // minFreq_ will be recalculated lazily on next eviction if needed,
                // but to be safe/correct we recompute now.
                recomputeMinFreq();
            }
        }
        keyNode_.erase(it);
        return true;
    }

    bool contains(const K& key) const override {
        return keyNode_.find(key) != keyNode_.end();
    }

    size_t size() const override { return keyNode_.size(); }
    size_t capacity() const override { return capacity_; }
    std::string name() const override { return "LFU"; }

    size_t hitCount() const override { return hits_; }
    size_t missCount() const override { return misses_; }
    size_t evictionCount() const override { return evictions_; }
    void resetStats() override { hits_ = misses_ = evictions_ = 0; }

private:
    struct Node {
        K key;
        V value;
        int freq;
    };
    using NodeIt = typename std::list<Node>::iterator;

    void touch(NodeIt nodeIt) {
        int oldFreq = nodeIt->freq;
        int newFreq = oldFreq + 1;

        Node moved = *nodeIt;
        moved.freq = newFreq;

        freqList_[oldFreq].erase(nodeIt);
        if (freqList_[oldFreq].empty()) {
            freqList_.erase(oldFreq);
            if (minFreq_ == oldFreq) {
                minFreq_ = newFreq;
            }
        }

        freqList_[newFreq].push_front(moved);
        keyNode_[moved.key] = freqList_[newFreq].begin();
    }

    void evictOne() {
        auto bucketIt = freqList_.find(minFreq_);
        if (bucketIt == freqList_.end() || bucketIt->second.empty()) {
            recomputeMinFreq();
            bucketIt = freqList_.find(minFreq_);
            if (bucketIt == freqList_.end() || bucketIt->second.empty()) return;
        }
        // Evict the least recently used key within the min-frequency bucket
        // (tie-break by recency, back of list = oldest in this bucket).
        auto& bucket = bucketIt->second;
        K victim = bucket.back().key;
        bucket.pop_back();
        if (bucket.empty()) {
            freqList_.erase(minFreq_);
        }
        keyNode_.erase(victim);
        ++evictions_;
    }

    void recomputeMinFreq() {
        int best = INT_MAX;
        for (const auto& [freq, lst] : freqList_) {
            if (!lst.empty() && freq < best) best = freq;
        }
        minFreq_ = (best == INT_MAX) ? 1 : best;
    }

    size_t capacity_;
    int minFreq_ = 1;

    std::unordered_map<int, std::list<Node>> freqList_;
    std::unordered_map<K, NodeIt> keyNode_;

    size_t hits_ = 0, misses_ = 0, evictions_ = 0;
};
