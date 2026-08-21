# Adaptive Cache Engine

An in-memory cache engine in modern C++ (C++17) that implements three classic
eviction policies — **LRU**, **LFU**, and **FIFO** — behind a common
interface, plus an **AdaptiveCacheEngine** that monitors access patterns at
runtime and automatically switches to whichever policy best fits the current
workload.

## Features

- **O(1) get/put** for every policy:
  - **LRU** — `unordered_map` + doubly linked list (`std::list`), MRU at front.
  - **LFU** — frequency-bucket technique: `unordered_map<int, list<Node>>`
    keyed by frequency, with a tracked `minFreq_` for O(1) eviction.
  - **FIFO** — `unordered_map` + `std::list` in pure insertion order.
- **Workload-aware policy selection** (`WorkloadStats`): tracks a sliding
  window of accesses and computes
  - *frequency skew* (favors LFU — a few hot keys dominate),
  - *recency locality* (favors LRU — recently touched keys get reused soon),
  - *uniformity* (favors FIFO — access pattern is close to random/scan).
- **Live policy migration**: when the engine decides to switch policies, it
  replays recently-seen keys into a freshly constructed policy object via a
  stats-free `peek()`, so switching doesn't corrupt cumulative hit/miss
  counters or the outgoing policy's internal state.
- **Benchmark suite** comparing all four (LRU/LFU/FIFO/Adaptive) across four
  synthetic workloads: hot-key, recency-locality, uniform-random, and a
  shifting workload that changes character over time.
- **Unit tests** (assertion-based, no external framework) covering eviction
  correctness, tie-breaking, capacity enforcement, and adaptive-engine
  stability.

## Project layout

```
adaptive-cache-engine/
├── include/
│   ├── ICachePolicy.h        # common interface (get/put/peek/erase/stats)
│   ├── LRUCache.h
│   ├── LFUCache.h
│   ├── FIFOCache.h
│   ├── WorkloadStats.h       # sliding-window access statistics
│   └── AdaptiveCacheEngine.h # policy selector + live migration
├── src/
│   └── main.cpp              # small usage demo
├── benchmark/
│   └── benchmark.cpp         # workload generators + comparative benchmark
├── tests/
│   └── tests.cpp             # correctness tests
└── CMakeLists.txt
```

## Build

Requires CMake ≥ 3.10 and a C++17 compiler.

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j
```

This produces three executables: `cache_demo`, `benchmark`, `tests`.

Without CMake, you can compile any target directly, e.g.:

```bash
g++ -std=c++17 -O2 -Iinclude benchmark/benchmark.cpp -o benchmark
```

## Run

```bash
./cache_demo     # small usage walkthrough of each policy + adaptive engine
./benchmark      # comparative hit-rate/eviction/timing across workloads
./tests          # correctness tests (exits non-zero on first failure)
```

## Design notes

### Why a frequency-bucket LFU instead of a heap?
A priority-queue/heap-based LFU gives O(log n) get/put. The bucket technique
(one doubly linked list per distinct frequency, plus a tracked `minFreq_`)
gets both operations down to true O(1), at the cost of slightly more
bookkeeping when a key's frequency changes (move it from bucket `f` to
bucket `f+1`).

### How does adaptive switching avoid thrashing?
`AdaptiveCacheEngine` only re-evaluates its policy choice every
`evalInterval_` accesses (default 500), not on every single `get`/`put`. The
decision itself is a simple rule over three scores computed from a sliding
window (default 1000 accesses):

```
uniformity > 0.8            -> FIFO   (ordering overhead isn't worth it)
skew > recency && skew > 0.6 -> LFU   (a few hot keys dominate)
recency >= skew && recency > 0.2 -> LRU (temporal locality present)
otherwise                   -> LRU   (safe default)
```

These thresholds are reasonable defaults for demo/benchmark purposes and
would be calibrated against real production traces in practice.

### How is state preserved across a policy switch?
`ICachePolicy::peek()` is a read-only lookup that never mutates recency
order, frequency counts, or hit/miss statistics. When the engine switches
policies it constructs a fresh policy object and replays a bounded shadow
list of recently-seen keys into it via `peek()` on the old policy /
`put()` on the new one, then resets the new policy's own local counters
(migration `put`s are not real workload evictions). The engine's own
cumulative hit/miss/eviction counters are tracked independently of the
currently-active policy object, so they survive switches intact.

## Example benchmark output

```
=== Shifting Workload (favors Adaptive) ===
Policy          Hits    Misses   Evictions   HitRate    Time(ms)  Switches
--------------------------------------------------------------------------
LRU            12985      7015        6815     0.649        0.83         -
LFU            10341      9659        9459     0.517        1.67         -
FIFO           12322      7678        7478     0.616        0.84         -
Adaptive       12985      7015        6815     0.649        3.70         -
```

On workloads that stay uniform in character, the adaptive engine converges
to (and matches) whichever static policy is best. Its real value shows on
workloads whose access pattern *changes over time*, where no single static
policy is optimal throughout — the point of the shifting-workload benchmark.
