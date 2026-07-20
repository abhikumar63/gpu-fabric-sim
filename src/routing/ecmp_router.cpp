#include "ecmp_router.hpp"

#include <functional>
#include <limits>
#include <queue>
#include <unordered_map>

namespace fabric {

const std::vector<std::vector<LinkId>>& EcmpRouter::shortest_paths(const ClosTopology& topo,
                                                                     NodeId src, NodeId dst) {
    auto key = std::make_pair(src, dst);
    auto it = path_cache_.find(key);
    if (it != path_cache_.end()) return it->second;

    // BFS from src, recording every predecessor link that achieves the
    // shortest hop-distance to each node (not just one), so we can later
    // enumerate every equal-cost shortest path — that's what ECMP means.
    const size_t n = topo.nodes().size();
    std::vector<int> dist(n, -1);
    std::vector<std::vector<std::pair<NodeId, LinkId>>> preds(n);

    std::queue<NodeId> q;
    dist[src] = 0;
    q.push(src);
    while (!q.empty()) {
        NodeId u = q.front();
        q.pop();
        for (LinkId lid : topo.outgoing(u)) {
            const Link& l = topo.link(lid);
            NodeId v = l.dst;
            if (dist[v] == -1) {
                dist[v] = dist[u] + 1;
                preds[v].push_back({u, lid});
                q.push(v);
            } else if (dist[v] == dist[u] + 1) {
                preds[v].push_back({u, lid});
            }
        }
    }

    std::vector<std::vector<LinkId>> all_paths;
    if (dist[dst] != -1) {
        std::vector<LinkId> current;
        std::function<void(NodeId)> backtrack = [&](NodeId node) {
            if (node == src) {
                std::vector<LinkId> path(current.rbegin(), current.rend());
                all_paths.push_back(std::move(path));
                return;
            }
            for (auto& [pred, lid] : preds[node]) {
                current.push_back(lid);
                backtrack(pred);
                current.pop_back();
            }
        };
        backtrack(dst);
    }

    auto [inserted_it, ok] = path_cache_.emplace(key, std::move(all_paths));
    return inserted_it->second;
}

std::vector<LinkId> EcmpRouter::route(const ClosTopology& topo, NodeId src, NodeId dst,
                                       FlowId flow_id) {
    const auto& paths = shortest_paths(topo, src, dst);
    if (paths.empty()) return {};
    // Standard ECMP flow hashing: same flow always takes the same path
    // (avoids reordering within a flow), different flows spread across paths.
    size_t idx = std::hash<FlowId>{}(flow_id) % paths.size();
    return paths[idx];
}

}  // namespace fabric
