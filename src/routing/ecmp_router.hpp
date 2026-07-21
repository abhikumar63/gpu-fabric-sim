#pragma once
#include <unordered_map>

#include "router.hpp"

namespace fabric {

// Static equal-cost multi-path routing, decided independently at each hop —
// this is how real ECMP-capable switches behave (each switch hashes the
// flow and picks among its own local equal-cost next-hops; there is no
// global path precomputed at the source). Never looks at link load. This
// is the baseline Phase 4's adaptive router is measured against.
class EcmpRouter : public Router {
public:
    std::optional<LinkId> next_hop(const ClosTopology& topo, NodeId current_node, NodeId dst,
                                    FlowId flow_id, SimTime now) override;

private:
    const std::vector<int>& dist_to(const ClosTopology& topo, NodeId dst);
    std::unordered_map<NodeId, std::vector<int>> dist_cache_;
};

}  // namespace fabric
