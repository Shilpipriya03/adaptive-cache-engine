#pragma once
#include "ICachePolicy.h"
#include <unordered_map>
#include <list>

// Least Recently Used cache.
// Doubly linked list keeps recency order (front = most recent, back = least recent).
// unordered_map gives O(1) lookup from key -> list iterator.
template <typename K, typename V>
class LRUCache : public ICachePolicy<K, V> {
public:
    explicit LRUCache(size_t capacity) : capacity_(capacity) {}

    void put(const K& key, const V& value) override {
        auto it = index_.find(key);
        if (it != index_.end()) {
            // Key exists: update value, move to front (most recently used).
            it->second->value = value;
            list_.splice(list_.begin(), list_, it->second);
            return;
        }

        if (list_.size() >= capacity_) {
            evictOne();
        }

        list_.push_front(Node{key, value});
        index_[key] = list_.begin();
    }

    std::optional<V> get(const K& key) override {
        auto it = index_.find(key);
        if (it == index_.end()) {
            ++misses_;
            return std::nullopt;
        }
        ++hits_;
        // Move accessed node to front.
        list_.splice(list_.begin(), list_, it->second);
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
        list_.erase(it->second);
        index_.erase(it);
        return true;
    }

    bool contains(const K& key) const override {
        return index_.find(key) != index_.end();
    }

    size_t size() const override { return list_.size(); }
    size_t capacity() const override { return capacity_; }
    std::string name() const override { return "LRU"; }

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
        if (list_.empty()) return;
        // Back of list = least recently used.
        index_.erase(list_.back().key);
        list_.pop_back();
        ++evictions_;
    }

    size_t capacity_;
    std::list<Node> list_;
    std::unordered_map<K, typename std::list<Node>::iterator> index_;

    size_t hits_ = 0, misses_ = 0, evictions_ = 0;
};
