#include "congestion_router.hpp"

#include <functional>
#include <limits>

namespace fabric {

const std::vector<int>& CongestionRouter::dist_to(const ClosTopology& topo, NodeId dst) {
    auto it = dist_cache_.find(dst);
    if (it != dist_cache_.end()) return it->second;
    auto [inserted, ok] = dist_cache_.emplace(dst, bfs_distances_from(topo, dst));
    return inserted->second;
}

std::optional<LinkId> CongestionRouter::next_hop(const ClosTopology& topo, NodeId current_node,
                                                  NodeId dst, FlowId flow_id, SimTime now) {
    if (current_node == dst) return std::nullopt;
    const auto& dist = dist_to(topo, dst);
    if (dist[current_node] <= 0) return std::nullopt;

    std::vector<LinkId> candidates;
    for (LinkId lid : topo.outgoing(current_node)) {
        NodeId v = topo.link(lid).dst;
        if (dist[v] == dist[current_node] - 1) candidates.push_back(lid);
    }
    if (candidates.empty()) return std::nullopt;
    if (candidates.size() == 1) return candidates[0];

    // Load score: queued flows plus 1 if a transmission is currently in
    // flight on the link. Lower is better. This is the same signal Phase 3
    // telemetry records (queue_depth), read live instead of from the log.
    auto load = [&](LinkId lid) {
        const Link& l = topo.link(lid);
        uint32_t score = static_cast<uint32_t>(l.queue.size());
        if (l.busy_until > now) score += 1;
        return score;
    };

    uint32_t best_load = std::numeric_limits<uint32_t>::max();
    for (LinkId lid : candidates) best_load = std::min(best_load, load(lid));

    std::vector<LinkId> best;
    for (LinkId lid : candidates) {
        if (load(lid) == best_load) best.push_back(lid);
    }

    size_t idx = std::hash<FlowId>{}(flow_id) % best.size();
    return best[idx];
}

}  // namespace fabric
