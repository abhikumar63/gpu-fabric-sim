#pragma once
#include <optional>
#include <vector>

#include "../topology/clos_generator.hpp"

namespace fabric {

// Strategy interface, decided PER HOP, not once per flow. Given where a
// flow currently sits and where it's ultimately headed, return the link to
// traverse next. This is what makes Phase 4's adaptive router a genuine
// mid-flight re-router: it's asked again at every hop boundary, so it can
// answer differently for the same flow's step 2 than it did for step 1, in
// response to congestion that appeared in between. ECMP (unmodified in
// spirit here) mirrors how a real switch's ECMP group works: an independent
// per-hop hash decision, not a source-computed end-to-end path.
//
// Returns nullopt if current_node has no forward-progress link toward dst
// (shouldn't happen on a connected fat-tree; kept explicit rather than
// asserting so a malformed topology fails a flow instead of crashing the sim).
class Router {
public:
    virtual ~Router() = default;
    virtual std::optional<LinkId> next_hop(const ClosTopology& topo, NodeId current_node,
                                            NodeId dst, FlowId flow_id, SimTime now) = 0;
};

// Shared by EcmpRouter and CongestionRouter: BFS shortest-hop distance from
// every node to `dst`, using the topology's adjacency. The fat-tree
// generator adds every link in both directions, so this graph is
// symmetric — distance(u -> dst) == distance(dst -> u) — which is why a
// single BFS rooted at dst gives every node's distance to dst.
std::vector<int> bfs_distances_from(const ClosTopology& topo, NodeId dst);

}  // namespace fabric
