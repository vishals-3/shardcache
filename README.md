# shardcache

[![CI](https://github.com/vishals3/shardcache/actions/workflows/ci.yml/badge.svg)](https://github.com/vishals3/shardcache/actions/workflows/ci.yml)

A distributed cache in modern C++17: sharded LRU/TTL local cache,
consistent hashing with virtual nodes, replication with quorum
reads/writes, write-ahead log durability, and read repair.
Header-only core, no dependencies. See ARCHITECTURE.md for semantics
and failure modes.

I built this to get hands-on with the parts of systems programming that
show up in backend/infrastructure interviews: lock striping, cache
eviction policy, TTL expiry, and measuring where contention actually is.

## Design

```mermaid
flowchart LR
  A[Put/Get key] --> B{hash(key) % 16}
  B --> S0[Shard 0<br/>mutex + unordered_map + LRU list]
  B --> S1[Shard 1<br/>...]
  B --> SN[Shard N<br/>...]
```

- **Sharding:** keys hash to one of 16 shards, each with its own mutex,
  `unordered_map`, and LRU list. Unrelated keys don't block each other.
- **TTL:** each entry stores a `steady_clock` expiry; expired entries are
  removed lazily on `Get` and counted in stats.
- **Eviction:** per-shard LRU (front = most recently used). Eviction is
  O(1) amortized and needs no global lock; the tradeoff is capacity is
  enforced per shard, so a hot shard can evict while others have room.
- **Stats:** hits, misses, evictions, expirations.

## Build, test, benchmark

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/shardcache_demo
./build/shardcache_bench
```

## Measured results

Local run (4-core container, g++ 13, Release, mixed 1/3 put + 2/3 get,
20k keys/thread):

| threads | throughput |
|---|---|
| 1 | 3.64 M ops/sec |
| 2 | 2.90 M ops/sec |
| 4 | 1.67 M ops/sec |
| 8 | 1.34 M ops/sec |

Throughput drops with threads here — that's the honest result, and it's
instructive: `Get` takes the shard's exclusive lock because it splices
the LRU list, and every operation allocates a key string. Next steps I'd
try: sampled LRU updates (only splice every Nth hit), `string_view`
lookups with heterogeneous hashing, and a read-mostly fast path.

## Usage

```cpp
#include "shardcache/cache.hpp"
shardcache::Cache cache(10000);                 // capacity, 16 shards
cache.Put("session:42", "token", std::chrono::minutes(5));
auto v = cache.Get("session:42");               // std::optional<std::string>
cache.Erase("session:42");
auto stats = cache.GetStats();                  // hits/misses/evictions/...
```

## Distributed layer (measured)

- Quorum writes/reads at replication factor 3 survive one node death;
  writes fail loudly when a majority is down.
- Stale replicas are healed by read repair; WAL replay recovers
  acknowledged writes after restart.
- Adding a 6th node moved **16.6%** of 10k keys (theory ~1/6);
  10k keys over 5 nodes balanced 1,703-2,186 keys/node.

## Layout

- `include/shardcache/cache.hpp` — the cache
- `tests/cache_test.cpp` — TTL, LRU, eviction, 8-thread concurrency tests
- `bench/bench.cpp` — throughput benchmark
- `.github/workflows/ci.yml` — build + test on every push

MIT licensed.
