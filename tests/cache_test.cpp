// Self-contained test harness (no external deps) so CI runs anywhere.
// Also wired for GoogleTest via -DSHARDCACHE_USE_GTEST=ON if available.
#include <cassert>
#include <iostream>
#include <thread>
#include <vector>
#include "shardcache/cache.hpp"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; \
  std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << " " #cond "\n"; } } while (0)

int main() {
  using namespace std::chrono_literals;
  { // basic put/get/erase
    shardcache::Cache c(100);
    c.Put("a", "1");
    CHECK(c.Get("a") == std::optional<std::string>("1"));
    CHECK(!c.Get("b").has_value());
    CHECK(c.Erase("a"));
    CHECK(!c.Get("a").has_value());
    CHECK(c.Size() == 0);
  }
  { // update in place
    shardcache::Cache c(100);
    c.Put("k", "v1"); c.Put("k", "v2");
    CHECK(c.Get("k") == std::optional<std::string>("v2"));
    CHECK(c.Size() == 1);
  }
  { // TTL expiry
    shardcache::Cache c(100);
    c.Put("t", "x", 30ms);
    CHECK(c.Get("t").has_value());
    std::this_thread::sleep_for(60ms);
    CHECK(!c.Get("t").has_value());
    CHECK(c.GetStats().expirations == 1);
  }
  { // LRU eviction: capacity 16, 1 shard => 16 max, oldest evicted
    shardcache::Cache c(16, 1);
    for (int i = 0; i < 20; ++i) c.Put("k" + std::to_string(i), "v");
    CHECK(c.Size() == 16);
    CHECK(!c.Get("k0").has_value());
    CHECK(c.Get("k19").has_value());
    CHECK(c.GetStats().evictions == 4);
  }
  { // recently-used survives eviction
    shardcache::Cache c(4, 1);
    c.Put("a","1"); c.Put("b","2"); c.Put("c","3"); c.Put("d","4");
    (void)c.Get("a");           // a now MRU
    c.Put("e","5");             // evicts b (LRU)
    CHECK(c.Get("a").has_value());
    CHECK(!c.Get("b").has_value());
  }
  { // concurrency smoke: 8 threads x 5000 ops, no crash, sane stats
    shardcache::Cache c(10000, 16);
    std::vector<std::thread> ts;
    for (int t = 0; t < 8; ++t) ts.emplace_back([&c, t] {
      for (int i = 0; i < 5000; ++i) {
        std::string k = "t" + std::to_string(t) + ":" + std::to_string(i % 500);
        c.Put(k, "v");
        (void)c.Get(k);
      }
    });
    for (auto& th : ts) th.join();
    auto st = c.GetStats();
    CHECK(st.hits + st.misses == 8u * 5000u);
    CHECK(c.Size() <= 10000);
  }
  if (failures == 0) std::cout << "all tests passed\n";
  return failures == 0 ? 0 : 1;
}
