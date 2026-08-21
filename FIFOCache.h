#pragma once
#include "ICachePolicy.h"
#include <unordered_map>
#include <list>

// First-In-First-Out cache: pure insertion order eviction, no recency/frequency
// re-ordering on access. Cheapest policy in terms of per-access bookkeeping —
// useful baseline and good for workloads with uniformly random access patterns
// where LRU/LFU overhead isn't justified.
template <typename K, typename V>
class FIFOCache : public ICachePolicy<K, V> {
public:
    explicit FIFOCache(size_t capacity) : capacity_(capacity) {}

    void put(const K& key, const V& value) override {
        auto it = index_.find(key);
        if (it != index_.end()) {
            // Update in place; FIFO order is insertion order, not touched on update.
            it->second->value = value;
            return;
        }

        if (queue_.size() >= capacity_) {
            evictOne();
        }

        queue_.push_front(Node{key, value});
        index_[key] = queue_.begin();
    }

    std::optional<V> get(const K& key) override {
        auto it = index_.find(key);
        if (it == index_.end()) {
            ++misses_;
            return std::nullopt;
        }
        ++hits_;
        // No reordering: FIFO ignores recency on read.
        return it->second->value;
    }

    std::optional<V> peek(const K& key) const override {
        auto it = index_.find(key);
        if (it == index_.end()) return std::nullopt;
        return it->second->value;
    }

    bool erase(const K& key) override {
        auto it = index_.find(key);
        if (it == index_.end()) return false;
        queue_.erase(it->second);
        index_.erase(it);
        return true;
    }

    bool contains(const K& key) const override {
        return index_.find(key) != index_.end();
    }

    size_t size() const override { return queue_.size(); }
    size_t capacity() const override { return capacity_; }
    std::string name() const override { return "FIFO"; }

    size_t hitCount() const override { return hits_; }
    size_t missCount() const override { return misses_; }
    size_t evictionCount() const override { return evictions_; }
    void resetStats() override { hits_ = misses_ = evictions_ = 0; }

private:
    struct Node {
        K key;
        V value;
    };

    void evictOne() {
        if (queue_.empty()) return;
        index_.erase(queue_.back().key);
        queue_.pop_back();
        ++evictions_;
    }

    size_t capacity_;
    std::list<Node> queue_;
    std::unordered_map<K, typename std::list<Node>::iterator> index_;

    size_t hits_ = 0, misses_ = 0, evictions_ = 0;
};
