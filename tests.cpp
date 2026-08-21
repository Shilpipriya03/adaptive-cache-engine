// Lightweight assertion-based tests (no external framework dependency).
// Run via the `tests` target; exits non-zero on first failure.

#include "LRUCache.h"
#include "LFUCache.h"
#include "FIFOCache.h"
#include "AdaptiveCacheEngine.h"

#include <cassert>
#include <iostream>

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::cerr << "FAILED: " << #cond << " at " << __FILE__ << ":" << __LINE__ << "\n"; \
        std::exit(1); \
    } \
} while (0)

void testLRUBasic() {
    LRUCache<int, std::string> c(2);
    c.put(1, "a");
    c.put(2, "b");
    CHECK(c.get(1).value() == "a");   // access 1 -> now MRU
    c.put(3, "c");                    // evicts 2 (LRU), since 1 was just touched
    CHECK(!c.contains(2));
    CHECK(c.contains(1));
    CHECK(c.contains(3));
    CHECK(c.hitCount() == 1);
    CHECK(c.missCount() == 0);
    CHECK(c.evictionCount() == 1);
    std::cout << "testLRUBasic passed\n";
}

void testLRUMiss() {
    LRUCache<int, int> c(2);
    auto v = c.get(42);
    CHECK(!v.has_value());
    CHECK(c.missCount() == 1);
    std::cout << "testLRUMiss passed\n";
}

void testLFUBasic() {
    LFUCache<int, std::string> c(2);
    c.put(1, "a");
    c.put(2, "b");
    c.get(1); // freq(1)=2, freq(2)=1
    c.put(3, "c"); // evicts key 2 (lowest freq)
    CHECK(!c.contains(2));
    CHECK(c.contains(1));
    CHECK(c.contains(3));
    CHECK(c.evictionCount() == 1);
    std::cout << "testLFUBasic passed\n";
}

void testLFUTieBreak() {
    // Equal frequency -> evict least recently added/used within that bucket.
    LFUCache<int, int> c(2);
    c.put(1, 10);
    c.put(2, 20);       // both freq=1
    c.put(3, 30);       // evicts key 1 (older within freq=1 bucket)
    CHECK(!c.contains(1));
    CHECK(c.contains(2));
    CHECK(c.contains(3));
    std::cout << "testLFUTieBreak passed\n";
}

void testFIFOBasic() {
    FIFOCache<int, int> c(2);
    c.put(1, 10);
    c.put(2, 20);
    c.get(1);        // FIFO: access does NOT affect eviction order
    c.put(3, 30);     // evicts key 1 (first inserted), despite recent access
    CHECK(!c.contains(1));
    CHECK(c.contains(2));
    CHECK(c.contains(3));
    std::cout << "testFIFOBasic passed\n";
}

void testCapacityRespected() {
    for (auto capacity : {1, 5, 10}) {
        LRUCache<int, int> lru(capacity);
        LFUCache<int, int> lfu(capacity);
        FIFOCache<int, int> fifo(capacity);
        for (int i = 0; i < 100; ++i) {
            lru.put(i, i);
            lfu.put(i, i);
            fifo.put(i, i);
        }
        CHECK(static_cast<int>(lru.size()) == capacity);
        CHECK(static_cast<int>(lfu.size()) == capacity);
        CHECK(static_cast<int>(fifo.size()) == capacity);
    }
    std::cout << "testCapacityRespected passed\n";
}

void testEraseAndContains() {
    LRUCache<int, int> c(3);
    c.put(1, 1);
    c.put(2, 2);
    CHECK(c.erase(1));
    CHECK(!c.contains(1));
    CHECK(!c.erase(1)); // already gone
    std::cout << "testEraseAndContains passed\n";
}

void testAdaptiveEngineRunsWithoutCrashing() {
    AdaptiveCacheEngine<int, int> engine(50, /*evalInterval=*/100, /*statsWindow=*/200);
    // Simulate a hot-key-heavy workload for a while, then a uniform one.
    for (int i = 0; i < 2000; ++i) {
        int key = (i % 20 == 0) ? (i % 500) : (i % 5); // mostly hot keys
        auto v = engine.get(key);
        if (!v.has_value()) engine.put(key, key);
    }
    for (int i = 0; i < 2000; ++i) {
        int key = 10000 + i; // all distinct -> uniform-ish
        auto v = engine.get(key);
        if (!v.has_value()) engine.put(key, key);
    }
    CHECK(engine.size() <= engine.capacity());
    CHECK(engine.hitCount() + engine.missCount() == 4000);
    std::cout << "testAdaptiveEngineRunsWithoutCrashing passed (switches="
              << engine.switchCount() << ", finalPolicy=" << engine.activePolicyName() << ")\n";
}

int main() {
    testLRUBasic();
    testLRUMiss();
    testLFUBasic();
    testLFUTieBreak();
    testFIFOBasic();
    testCapacityRespected();
    testEraseAndContains();
    testAdaptiveEngineRunsWithoutCrashing();
    std::cout << "\nAll tests passed.\n";
    return 0;
}
