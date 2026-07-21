#include "ecmp_router.hpp"

#include <functional>

namespace fabric {

const std::vector<int>& EcmpRouter::dist_to(const ClosTopology& topo, NodeId dst) {
    auto it = dist_cache_.find(dst);
    if (it != dist_cache_.end()) return it->second;
    auto [inserted, ok] = dist_cache_.emplace(dst, bfs_distances_from(topo, dst));
    return inserted->second;
}

std::optional<LinkId> EcmpRouter::next_hop(const ClosTopology& topo, NodeId current_node,
                                            NodeId dst, FlowId flow_id, SimTime /*now*/) {
    if (current_node == dst) return std::nullopt;
    const auto& dist = dist_to(topo, dst);
    if (dist[current_node] <= 0) return std::nullopt;

    std::vector<LinkId> candidates;
    for (LinkId lid : topo.outgoing(current_node)) {
        NodeId v = topo.link(lid).dst;
        if (dist[v] == dist[current_node] - 1) candidates.push_back(lid);
    }
    if (candidates.empty()) return std::nullopt;

    // Same flow always takes the same choice at a given hop (no reordering
    // within a flow); different flows spread across the candidate set.
    size_t idx = std::hash<FlowId>{}(flow_id) % candidates.size();
    return candidates[idx];
}

}  // namespace fabric
