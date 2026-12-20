#include <cstdio>
#include <iostream>
#include <set>
#include "shardcache/cluster.hpp"
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; \
  std::cerr << "FAIL " << __LINE__ << " " #cond "\n"; } } while (0)
int main() {
  using namespace shardcache;
  { // replication + quorum survive one node death (RF=3)
    Cluster c({"n1","n2","n3","n4","n5"}, 3);
    CHECK(c.Put("user:1", "alice"));
    auto owners = c.Owners("user:1");
    CHECK(owners.size() == 3);
    CHECK(std::set<std::string>(owners.begin(), owners.end()).size() == 3);
    c.KillNode(owners[0]);
    CHECK(c.Get("user:1") == std::optional<std::string>("alice"));
    c.KillNode(owners[1]);  // majority lost: write must fail
    CHECK(!c.Put("user:2", "bob"));
  }
  { // read repair: stale replica healed by a quorum read
    Cluster c({"n1","n2","n3"}, 3);
    CHECK(c.Put("k", "v1"));
    auto owners = c.Owners("k");
    c.KillNode(owners[2]);
    CHECK(c.Put("k", "v2"));          // written to 2 of 3
    c.ReviveNode(owners[2]);          // stale: still v1
    CHECK(c.Get("k") == std::optional<std::string>("v2"));
    auto healed = c.GetNode(owners[2]).GetLocal("k");
    CHECK(healed && healed->value == "v2");
  }
  { // WAL durability: new cluster replays log and recovers data
    const char* wal = "/tmp/shardcache_test.wal";
    std::remove(wal);
    { Cluster c({"n1","n2","n3"}, 3, wal); CHECK(c.Put("a","1")); CHECK(c.Put("b","2")); }
    Cluster recovered({"n1","n2","n3"}, 3, wal);
    CHECK(recovered.Get("a") == std::optional<std::string>("1"));
    CHECK(recovered.Get("b") == std::optional<std::string>("2"));
    std::remove(wal);
  }
  { // consistent hashing: adding a node moves a bounded share of keys
    Ring before(128), after(128);
    for (auto n : {"n1","n2","n3","n4","n5"}) { before.AddNode(n); after.AddNode(n); }
    after.AddNode("n6");
    int moved = 0, total = 10000;
    for (int i = 0; i < total; ++i) {
      std::string k = "key:" + std::to_string(i);
      if (before.Owners(k,1) != after.Owners(k,1)) ++moved;
    }
    double frac = double(moved)/total;
    std::cout << "key movement on 5->6 nodes: " << frac*100 << "%\n";
    CHECK(frac > 0.05 && frac < 0.35);   // ~1/6 expected, not ~all
  }
  { // load balance across nodes is roughly even with vnodes
    Cluster c({"n1","n2","n3","n4","n5"}, 1);
    for (int i = 0; i < 10000; ++i) c.Put("key:"+std::to_string(i), "v");
    for (auto n : {"n1","n2","n3","n4","n5"}) {
      std::size_t keys = c.GetNode(n).Keys();
      std::cout << n << " keys=" << keys << "\n";
      CHECK(keys > 1200 && keys < 2800);  // mean 2000
    }
  }
  if (!failures) std::cout << "all cluster tests passed\n";
  return failures ? 1 : 0;
}
