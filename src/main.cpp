// Tiny CLI demo: shardcache put/get/stats in one process run.
#include <iostream>
#include <string>
#include "shardcache/cache.hpp"

int main() {
  shardcache::Cache cache(1000);
  cache.Put("greeting", "hello");
  cache.Put("session:42", "token", std::chrono::milliseconds(5000));
  std::cout << "greeting=" << cache.Get("greeting").value_or("<miss>") << "\n";
  std::cout << "missing=" << cache.Get("nope").value_or("<miss>") << "\n";
  auto st = cache.GetStats();
  std::cout << "hits=" << st.hits << " misses=" << st.misses
            << " size=" << cache.Size() << "\n";
  return 0;
}
