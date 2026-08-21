// Benchmark harness for the Adaptive Cache Engine.
//
// Generates three canonical workload types and measures hit rate + eviction
// count for LRU, LFU, FIFO individually, then for the AdaptiveCacheEngine,
// to demonstrate that adaptive selection tracks (or beats) the best static
// policy across changing access patterns.

#include "LRUCache.h"
#include "LFUCache.h"
#include "FIFOCache.h"
#include "AdaptiveCacheEngine.h"

#include <iostream>
#include <iomanip>
#include <random>
#include <vector>
#include <string>
#include <chrono>
#include <functional>

using Clock = std::chrono::high_resolution_clock;

// ---------- Workload generators ----------

// Zipfian-ish hot-key workload: a small set of keys gets accessed very
// frequently (favors LFU).
std::vector<int> generateHotKeyWorkload(size_t n, int keySpace, double hotFraction = 0.05,
                                         double hotAccessProb = 0.9, unsigned seed = 42) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> coin(0.0, 1.0);
    int hotKeys = std::max(1, static_cast<int>(keySpace * hotFraction));
    std::uniform_int_distribution<int> hotDist(0, hotKeys - 1);
    std::uniform_int_distribution<int> coldDist(hotKeys, keySpace - 1);

    std::vector<int> out;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (coin(rng) < hotAccessProb) out.push_back(hotDist(rng));
        else out.push_back(coldDist(rng));
    }
    return out;
}

// Sequential-locality workload: bursts of recently-touched keys get reused
// within a short window before moving on (favors LRU).
std::vector<int> generateRecencyWorkload(size_t n, int keySpace, int burstSize = 20,
                                          double repeatProb = 0.7, unsigned seed = 7) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> coin(0.0, 1.0);
    std::uniform_int_distribution<int> keyDist(0, keySpace - 1);

    std::vector<int> out;
    out.reserve(n);
    std::vector<int> recentBurst;
    for (size_t i = 0; i < n; ++i) {
        if (!recentBurst.empty() && coin(rng) < repeatProb) {
            std::uniform_int_distribution<int> pick(0, static_cast<int>(recentBurst.size()) - 1);
            out.push_back(recentBurst[pick(rng)]);
        } else {
            int k = keyDist(rng);
            out.push_back(k);
            recentBurst.push_back(k);
            if (static_cast<int>(recentBurst.size()) > burstSize) {
                recentBurst.erase(recentBurst.begin());
            }
        }
    }
    return out;
}

// Uniform-random / scan workload: nearly every access is a distinct key
// (favors FIFO — cheap bookkeeping since ordering doesn't help hit rate).
std::vector<int> generateUniformWorkload(size_t n, int keySpace, unsigned seed = 99) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> keyDist(0, keySpace - 1);
    std::vector<int> out;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) out.push_back(keyDist(rng));
    return out;
}

// Mixed/shifting workload: concatenates phases of different patterns to
// simulate a workload that changes character over time -- this is where
// the adaptive engine should shine relative to any single static policy.
std::vector<int> generateShiftingWorkload(size_t phaseLen, int keySpace) {
    std::vector<int> out;
    auto hot = generateHotKeyWorkload(phaseLen, keySpace, 0.05, 0.9, 1);
    auto rec = generateRecencyWorkload(phaseLen, keySpace, 20, 0.7, 2);
    auto uni = generateUniformWorkload(phaseLen, keySpace, 3);
    out.insert(out.end(), hot.begin(), hot.end());
    out.insert(out.end(), rec.begin(), rec.end());
    out.insert(out.end(), uni.begin(), uni.end());
    out.insert(out.end(), hot.begin(), hot.end());
    return out;
}

// ---------- Benchmark runner ----------

struct BenchResult {
    std::string policy;
    size_t hits = 0, misses = 0, evictions = 0;
    double hitRate = 0.0;
    double elapsedMs = 0.0;
    size_t switches = 0; // only meaningful for adaptive
};

template <typename CacheT>
BenchResult runStatic(const std::string& name, CacheT& cache, const std::vector<int>& workload) {
    auto start = Clock::now();
    for (int key : workload) {
        auto v = cache.get(key);
        if (!v.has_value()) {
            cache.put(key, key * 10); // trivial "compute" value on miss
        }
    }
    auto end = Clock::now();

    BenchResult r;
    r.policy = name;
    r.hits = cache.hitCount();
    r.misses = cache.missCount();
    r.evictions = cache.evictionCount();
    r.hitRate = (r.hits + r.misses == 0) ? 0.0 : static_cast<double>(r.hits) / (r.hits + r.misses);
    r.elapsedMs = std::chrono::duration<double, std::milli>(end - start).count();
    return r;
}

BenchResult runAdaptive(AdaptiveCacheEngine<int, int>& cache, const std::vector<int>& workload) {
    auto start = Clock::now();
    for (int key : workload) {
        auto v = cache.get(key);
        if (!v.has_value()) {
            cache.put(key, key * 10);
        }
    }
    auto end = Clock::now();

    BenchResult r;
    r.policy = "Adaptive";
    r.hits = cache.hitCount();
    r.misses = cache.missCount();
    r.evictions = cache.evictionCount();
    r.hitRate = cache.hitRate();
    r.elapsedMs = std::chrono::duration<double, std::milli>(end - start).count();
    r.switches = cache.switchCount();
    return r;
}

void printHeader(const std::string& title) {
    std::cout << "\n=== " << title << " ===\n";
    std::cout << std::left << std::setw(10) << "Policy"
              << std::right << std::setw(10) << "Hits"
              << std::setw(10) << "Misses"
              << std::setw(12) << "Evictions"
              << std::setw(10) << "HitRate"
              << std::setw(12) << "Time(ms)"
              << std::setw(10) << "Switches" << "\n";
    std::cout << std::string(74, '-') << "\n";
}

void printRow(const BenchResult& r) {
    std::cout << std::left << std::setw(10) << r.policy
              << std::right << std::setw(10) << r.hits
              << std::setw(10) << r.misses
              << std::setw(12) << r.evictions
              << std::setw(10) << std::fixed << std::setprecision(3) << r.hitRate
              << std::setw(12) << std::fixed << std::setprecision(2) << r.elapsedMs
              << std::setw(10) << (r.switches ? std::to_string(r.switches) : "-") << "\n";
}

void benchmarkWorkload(const std::string& title, const std::vector<int>& workload,
                        size_t cacheCapacity) {
    printHeader(title);

    {
        LRUCache<int, int> lru(cacheCapacity);
        printRow(runStatic("LRU", lru, workload));
    }
    {
        LFUCache<int, int> lfu(cacheCapacity);
        printRow(runStatic("LFU", lfu, workload));
    }
    {
        FIFOCache<int, int> fifo(cacheCapacity);
        printRow(runStatic("FIFO", fifo, workload));
    }
    {
        AdaptiveCacheEngine<int, int> adaptive(cacheCapacity, /*evalInterval=*/300, /*statsWindow=*/800);
        printRow(runAdaptive(adaptive, workload));
    }
}

int main() {
    const size_t N = 20000;
    const int KEY_SPACE = 2000;
    const size_t CAPACITY = 200;

    std::cout << "Adaptive Cache Engine - Benchmark Suite\n";
    std::cout << "Cache capacity: " << CAPACITY << ", key space: " << KEY_SPACE << "\n";

    auto hotWorkload = generateHotKeyWorkload(N, KEY_SPACE);
    benchmarkWorkload("Hot-Key Workload (favors LFU)", hotWorkload, CAPACITY);

    auto recencyWorkload = generateRecencyWorkload(N, KEY_SPACE);
    benchmarkWorkload("Recency-Locality Workload (favors LRU)", recencyWorkload, CAPACITY);

    auto uniformWorkload = generateUniformWorkload(N, KEY_SPACE);
    benchmarkWorkload("Uniform-Random Workload (favors FIFO)", uniformWorkload, CAPACITY);

    auto shiftingWorkload = generateShiftingWorkload(N / 4, KEY_SPACE);
    benchmarkWorkload("Shifting Workload (favors Adaptive)", shiftingWorkload, CAPACITY);

    std::cout << "\nDone.\n";
    return 0;
}
