#pragma once
#include <string>
#include <optional>
#include <cstddef>

// Generic interface every eviction policy must implement.
// Keys and values are templated as strings/ints at the Cache layer;
// here we keep it simple and use long keys / string values for the demo,
// but the interface is written so it's easy to templatize further.
template <typename K, typename V>
class ICachePolicy {
public:
    virtual ~ICachePolicy() = default;

    // Insert or update a key-value pair. Triggers eviction internally if needed.
    virtual void put(const K& key, const V& value) = 0;

    // Look up a key. Returns std::nullopt on miss.
    // Updates internal recency/frequency bookkeeping on hit.
    virtual std::optional<V> get(const K& key) = 0;

    // Read-only peek: returns the value without affecting recency/frequency
    // ordering or hit/miss statistics. Used for policy migration and inspection.
    virtual std::optional<V> peek(const K& key) const = 0;

    // Remove a key explicitly (not counted as eviction).
    virtual bool erase(const K& key) = 0;

    virtual bool contains(const K& key) const = 0;

    virtual size_t size() const = 0;
    virtual size_t capacity() const = 0;

    virtual std::string name() const = 0;

    // Stats
    virtual size_t hitCount() const = 0;
    virtual size_t missCount() const = 0;
    virtual size_t evictionCount() const = 0;
    virtual void resetStats() = 0;
};
