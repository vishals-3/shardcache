# Architecture and failure modes

## Layers
1. **Local cache** (`cache.hpp`): sharded LRU/TTL, lock striping.
2. **Ring** (`ring.hpp`): consistent hashing, 128 virtual nodes/node,
   FNV-1a + splitmix64 finalizer.
3. **Cluster** (`cluster.hpp`): replication, quorum, WAL, read repair.
   In-process simulation — nodes are objects, failures are explicit
   (`KillNode`), so semantics are deterministic and testable. A TCP
   transport would slot in behind the same Node interface.

## Semantics
- Replication factor 3, quorum = majority. Write acks only if a
  majority of replicas stored it; otherwise the write fails loudly
  instead of silently diverging.
- Versions are a logical clock; quorum read returns the newest
  version and read-repairs stale/missing replicas.
- WAL appends every quorum-acknowledged write; a fresh cluster
  replays it to recover state.

## Failure modes tested
- One replica down (RF=3): reads and writes still succeed.
- Majority down: writes fail rather than ack unreplicated data.
- Replica misses a write, rejoins stale: quorum read heals it.
- Crash/restart: WAL replay recovers acknowledged writes.
- Node joins: only ~16.6% of keys move (5->6 nodes, measured over
  10k keys; theory ~1/6), vs ~all keys under modulo hashing.
- Load balance: 10k keys over 5 nodes landed 1,703-2,186 per node.

## Tradeoffs / not done
- No consensus (Raft/Paxos): quorum + versions gives eventual
  consistency with read repair, not linearizability. Concurrent
  writes to the same key resolve last-writer-wins by logical clock.
- No gossip/membership protocol, no anti-entropy background sync,
  no tombstones (deletes are local), WAL is append-only with no
  compaction or fsync policy. Each is a deliberate scope cut,
  listed here rather than hidden.
