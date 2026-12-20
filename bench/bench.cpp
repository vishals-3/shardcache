// Micro-benchmark: mixed put/get throughput, single vs multi-thread.
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>
#include "shardcache/cache.hpp"

static double Run(int threads, int ops_per_thread) {
  shardcache::Cache c(100000, 16);
  auto start = std::chrono::steady_clock::now();
  std::vector<std::thread> ts;
  for (int t = 0; t < threads; ++t) ts.emplace_back([&, t] {
    for (int i = 0; i < ops_per_thread; ++i) {
      std::string k = "t" + std::to_string(t) + ":key:" + std::to_string(i % 20000);
      if (i % 3 == 0) c.Put(k, "value");
      else (void)c.Get(k);
    }
  });
  for (auto& th : ts) th.join();
  auto secs = std::chrono::duration<double>(
      std::chrono::steady_clock::now() - start).count();
  return threads * ops_per_thread / secs / 1e6;  // M ops/sec
}

int main() {
  for (int t : {1, 2, 4, 8})
    std::printf("threads=%d  %.2f M ops/sec\n", t, Run(t, 300000));
  return 0;
}
