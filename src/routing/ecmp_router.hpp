#pragma once
#include <map>
#include <utility>

#include "router.hpp"

namespace fabric {

// Static equal-cost multi-path routing. Finds all shortest (min-hop) paths
// between src and dst once per (src, dst) pair (cached), then deterministically
// picks one per-flow via hash(flow_id) — the standard ECMP flow-hashing model.
// Never looks at link load. This is the baseline Phase 4 must beat.
class EcmpRouter : public Router {
public:
    std::vector<LinkId> route(const ClosTopology& topo, NodeId src, NodeId dst,
                               FlowId flow_id) override;

private:
    const std::vector<std::vector<LinkId>>& shortest_paths(const ClosTopology& topo, NodeId src,
                                                             NodeId dst);

    std::map<std::pair<NodeId, NodeId>, std::vector<std::vector<LinkId>>> path_cache_;
};

}  // namespace fabric
