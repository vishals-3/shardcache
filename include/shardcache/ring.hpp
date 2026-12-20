#pragma once
// Consistent hashing ring with virtual nodes.
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace shardcache {

inline std::uint64_t Hash64(const std::string& s) {
  // FNV-1a 64 with a splitmix64 finalizer for better avalanche.
  std::uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
  h ^= h >> 30; h *= 0xbf58476d1ce4e5b9ULL;
  h ^= h >> 27; h *= 0x94d049bb133111ebULL;
  return h ^ (h >> 31);
}

class Ring {
 public:
  explicit Ring(int vnodes_per_node = 128) : vnodes_(vnodes_per_node) {}

  void AddNode(const std::string& node) {
    for (int i = 0; i < vnodes_; ++i)
      ring_.push_back({Hash64(node + "#" + std::to_string(i)), node});
    std::sort(ring_.begin(), ring_.end());
  }
  void RemoveNode(const std::string& node) {
    ring_.erase(std::remove_if(ring_.begin(), ring_.end(),
                [&](const auto& e) { return e.second == node; }), ring_.end());
  }
  // First `count` distinct nodes clockwise from key's position.
  std::vector<std::string> Owners(const std::string& key, int count) const {
    std::vector<std::string> out;
    if (ring_.empty()) return out;
    std::uint64_t h = Hash64(key);
    auto it = std::lower_bound(ring_.begin(), ring_.end(), h,
        [](const auto& e, std::uint64_t v) { return e.first < v; });
    for (std::size_t n = 0; n < ring_.size() && (int)out.size() < count; ++n) {
      const auto& node = ring_[(it - ring_.begin() + n) % ring_.size()].second;
      if (std::find(out.begin(), out.end(), node) == out.end()) out.push_back(node);
    }
    return out;
  }
  std::size_t Size() const { return ring_.size(); }

 private:
  int vnodes_;
  std::vector<std::pair<std::uint64_t, std::string>> ring_;
};

}  // namespace shardcache
