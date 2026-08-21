// Simple usage demo for the Adaptive Cache Engine.
// Shows manual construction of each policy plus the adaptive engine
// auto-switching as the workload character changes.

#include "LRUCache.h"
#include "LFUCache.h"
#include "FIFOCache.h"
#include "AdaptiveCacheEngine.h"

#include <iostream>

int main() {
    std::cout << "=== Adaptive Cache Engine Demo ===\n\n";

    std::cout << "-- LRU Cache (capacity 3) --\n";
    LRUCache<int, std::string> lru(3);
    lru.put(1, "one");
    lru.put(2, "two");
    lru.put(3, "three");
    lru.get(1);              // touch 1, making 2 the LRU
    lru.put(4, "four");      // evicts 2
    std::cout << "contains(2): " << lru.contains(2) << " (expected 0)\n";
    std::cout << "contains(1): " << lru.contains(1) << " (expected 1)\n";
    std::cout << "hits=" << lru.hitCount() << " misses=" << lru.missCount()
              << " evictions=" << lru.evictionCount() << "\n\n";

    std::cout << "-- LFU Cache (capacity 3) --\n";
    LFUCache<int, std::string> lfu(3);
    lfu.put(1, "one");
    lfu.put(2, "two");
    lfu.put(3, "three");
    lfu.get(1); lfu.get(1); lfu.get(2); // 1:freq3, 2:freq2, 3:freq1
    lfu.put(4, "four");                 // evicts 3 (lowest freq)
    std::cout << "contains(3): " << lfu.contains(3) << " (expected 0)\n";
    std::cout << "contains(1): " << lfu.contains(1) << " (expected 1)\n\n";

    std::cout << "-- FIFO Cache (capacity 3) --\n";
    FIFOCache<int, std::string> fifo(3);
    fifo.put(1, "one");
    fifo.put(2, "two");
    fifo.put(3, "three");
    fifo.get(1);           // access ignored for eviction order
    fifo.put(4, "four");   // evicts 1 (first in)
    std::cout << "contains(1): " << fifo.contains(1) << " (expected 0)\n";
    std::cout << "contains(2): " << fifo.contains(2) << " (expected 1)\n\n";

    std::cout << "-- Adaptive Cache Engine (capacity 50) --\n";
    AdaptiveCacheEngine<int, int> engine(50, /*evalInterval=*/200, /*statsWindow=*/400);
    engine.setVerbose(true);

    std::cout << "Phase 1: hot-key workload (a few keys dominate)...\n";
    for (int i = 0; i < 1000; ++i) {
        int key = (i % 10 == 0) ? (100 + i % 40) : (i % 5); // 90% hits on 5 hot keys
        auto v = engine.get(key);
        if (!v.has_value()) engine.put(key, key);
    }
    std::cout << "  Active policy after phase 1: " << engine.activePolicyName() << "\n";

    std::cout << "Phase 2: uniform/scan workload (mostly distinct keys)...\n";
    for (int i = 0; i < 1000; ++i) {
        int key = 5000 + i;
        auto v = engine.get(key);
        if (!v.has_value()) engine.put(key, key);
    }
    std::cout << "  Active policy after phase 2: " << engine.activePolicyName() << "\n";

    std::cout << "\nFinal stats: hits=" << engine.hitCount()
              << " misses=" << engine.missCount()
              << " hitRate=" << engine.hitRate()
              << " policySwitches=" << engine.switchCount() << "\n";

    std::cout << "\nRun the `benchmark` target for full comparative results across workloads.\n";
    return 0;
}
