#include "router.hpp"

#include <queue>

namespace fabric {

std::vector<int> bfs_distances_from(const ClosTopology& topo, NodeId dst) {
    const size_t n = topo.nodes().size();
    std::vector<int> dist(n, -1);
    std::queue<NodeId> q;
    dist[dst] = 0;
    q.push(dst);
    while (!q.empty()) {
        NodeId u = q.front();
        q.pop();
        for (LinkId lid : topo.outgoing(u)) {
            NodeId v = topo.link(lid).dst;
            if (dist[v] == -1) {
                dist[v] = dist[u] + 1;
                q.push(v);
            }
        }
    }
    return dist;
}

}  // namespace fabric
