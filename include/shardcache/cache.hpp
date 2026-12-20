#pragma once
// shardcache: a sharded, thread-safe in-memory key-value cache with
// per-entry TTL and LRU eviction. C++17, header-only core.
#include <chrono>
#include <cstddef>
#include <list>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <atomic>
#include <memory>

namespace shardcache {

class Cache {
 public:
  struct Stats {
    std::size_t hits = 0, misses = 0, evictions = 0, expirations = 0;
  };

  // capacity = max live entries across all shards.
  explicit Cache(std::size_t capacity, std::size_t shard_count = 16)
      : capacity_(capacity == 0 ? 1 : capacity) {
    if (shard_count == 0) shard_count = 1;
    shards_.reserve(shard_count);
    for (std::size_t i = 0; i < shard_count; ++i) shards_.push_back(std::make_unique<Shard>());
  }

  // Insert or update. ttl <= 0 means no expiry.
  void Put(std::string key, std::string value,
           std::chrono::milliseconds ttl = std::chrono::milliseconds(0)) {
    Shard& s = ShardFor(key);
    std::unique_lock lock(s.mu);
    auto it = s.map.find(key);
    auto expiry = ttl.count() > 0 ? Clock::now() + ttl : TimePoint::max();
    if (it != s.map.end()) {
      it->second.value = std::move(value);
      it->second.expiry = expiry;
      s.lru.splice(s.lru.begin(), s.lru, it->second.lru_it);
      return;
    }
    s.lru.push_front(key);
    s.map.emplace(std::move(key),
                  Entry{std::move(value), expiry, s.lru.begin()});
    ++size_;
    EvictIfNeeded(s);
  }

  std::optional<std::string> Get(const std::string& key) {
    Shard& s = ShardFor(key);
    std::unique_lock lock(s.mu);
    auto it = s.map.find(key);
    if (it == s.map.end()) { ++s.stats.misses; return std::nullopt; }
    if (Clock::now() >= it->second.expiry) {
      Erase(s, it);
      ++s.stats.expirations; ++s.stats.misses;
      return std::nullopt;
    }
    s.lru.splice(s.lru.begin(), s.lru, it->second.lru_it);
    ++s.stats.hits;
    return it->second.value;
  }

  bool Erase(const std::string& key) {
    Shard& s = ShardFor(key);
    std::unique_lock lock(s.mu);
    auto it = s.map.find(key);
    if (it == s.map.end()) return false;
    Erase(s, it);
    return true;
  }

  std::size_t Size() const { return size_.load(); }
  std::size_t Capacity() const { return capacity_; }

  Stats GetStats() const {
    Stats total;
    for (auto& sp : shards_) {
      std::shared_lock lock(sp->mu);
      total.hits += sp->stats.hits; total.misses += sp->stats.misses;
      total.evictions += sp->stats.evictions;
      total.expirations += sp->stats.expirations;
    }
    return total;
  }

 private:
  using Clock = std::chrono::steady_clock;
  using TimePoint = Clock::time_point;
  struct Entry {
    std::string value;
    TimePoint expiry;
    std::list<std::string>::iterator lru_it;
  };
  struct Shard {
    mutable std::shared_mutex mu;
    std::unordered_map<std::string, Entry> map;
    std::list<std::string> lru;  // front = most recently used
    Stats stats;
  };

  Shard& ShardFor(const std::string& key) {
    return *shards_[std::hash<std::string>{}(key) % shards_.size()];
  }
  void Erase(Shard& s, typename std::unordered_map<std::string, Entry>::iterator it) {
    s.lru.erase(it->second.lru_it);
    s.map.erase(it);
    --size_;
  }
  // Evict least-recently-used entries from this shard while over capacity.
  // Per-shard eviction keeps Put O(1) amortized without a global lock.
  void EvictIfNeeded(Shard& s) {
    std::size_t per_shard = capacity_ / shards_.size();
    if (per_shard == 0) per_shard = 1;
    while (s.map.size() > per_shard && !s.lru.empty()) {
      auto it = s.map.find(s.lru.back());
      if (it != s.map.end()) { Erase(s, it); ++s.stats.evictions; }
      else s.lru.pop_back();
    }
  }

  std::size_t capacity_;
  std::vector<std::unique_ptr<Shard>> shards_;
  std::atomic<std::size_t> size_{0};
};

}  // namespace shardcache
