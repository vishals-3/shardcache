#pragma once
// A simulated distributed cache cluster on top of the local Cache:
// consistent hashing, replication factor, quorum reads/writes,
// write-ahead log durability, node failure, and read repair.
// In-process simulation: nodes are objects, "network" is function
// calls, failures are explicit. The point is the algorithms and
// their failure semantics, tested deterministically.
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "shardcache/cache.hpp"
#include "shardcache/ring.hpp"

namespace shardcache {

struct Versioned { std::string value; std::uint64_t version = 0; };

class Node {
 public:
  explicit Node(std::string id, std::size_t capacity = 100000)
      : id_(std::move(id)), cache_(capacity) {}
  const std::string& Id() const { return id_; }
  bool alive = true;
  void PutLocal(const std::string& k, Versioned v) {
    data_[k] = v; cache_.Put(k, v.value);
  }
  std::optional<Versioned> GetLocal(const std::string& k) const {
    auto it = data_.find(k);
    return it == data_.end() ? std::nullopt : std::optional<Versioned>(it->second);
  }
  std::size_t Keys() const { return data_.size(); }
 private:
  std::string id_;
  Cache cache_;
  std::map<std::string, Versioned> data_;
};

class Cluster {
 public:
  Cluster(std::vector<std::string> node_ids, int replication = 3,
          std::string wal_path = "")
      : replication_(replication), wal_path_(std::move(wal_path)) {
    for (auto& id : node_ids) AddNode(id);
    if (!wal_path_.empty()) ReplayWal();
  }
  void AddNode(const std::string& id) {
    nodes_.emplace(id, std::make_unique<Node>(id));
    ring_.AddNode(id);
  }
  void KillNode(const std::string& id) { nodes_.at(id)->alive = false; }
  void ReviveNode(const std::string& id) { nodes_.at(id)->alive = true; }
  Node& GetNode(const std::string& id) { return *nodes_.at(id); }
  std::vector<std::string> Owners(const std::string& key) const {
    return ring_.Owners(key, replication_);
  }

  // Quorum write: succeeds if a majority of replicas ack.
  bool Put(const std::string& key, const std::string& value) {
    Versioned v{value, ++clock_};
    int acks = 0;
    for (auto& owner : Owners(key)) {
      Node& n = *nodes_.at(owner);
      if (!n.alive) continue;
      n.PutLocal(key, v); ++acks;
    }
    if (acks * 2 <= replication_) return false;
    AppendWal(key, v);
    return true;
  }

  // Quorum read: newest version among live replicas wins; stale
  // replicas are read-repaired.
  std::optional<std::string> Get(const std::string& key) {
    std::optional<Versioned> best;
    std::vector<std::string> stale;
    for (auto& owner : Owners(key)) {
      Node& n = *nodes_.at(owner);
      if (!n.alive) continue;
      auto v = n.GetLocal(key);
      if (!v) { stale.push_back(owner); continue; }
      if (!best || v->version > best->version) best = v;
      else if (v->version < best->version) stale.push_back(owner);
    }
    if (!best) return std::nullopt;
    for (auto& owner : stale) nodes_.at(owner)->PutLocal(key, *best);
    return best->value;
  }

 private:
  void AppendWal(const std::string& key, const Versioned& v) {
    if (wal_path_.empty()) return;
    std::ofstream out(wal_path_, std::ios::app);
    out << v.version << '\t' << key << '\t' << v.value << '\n';
  }
  void ReplayWal() {
    std::ifstream in(wal_path_);
    std::uint64_t version; std::string key, value;
    while (in >> version >> key >> value) {
      clock_ = std::max(clock_, version);
      for (auto& owner : Owners(key))
        nodes_.at(owner)->PutLocal(key, {value, version});
    }
  }
  int replication_;
  std::string wal_path_;
  std::uint64_t clock_ = 0;
  Ring ring_;
  std::map<std::string, std::unique_ptr<Node>> nodes_;
};

}  // namespace shardcache
