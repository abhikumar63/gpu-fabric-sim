#pragma once
#include <vector>

#include "../topology/clos_generator.hpp"

namespace fabric {

// Strategy interface: given a topology and a src/dst pair, return the
// sequence of link ids the flow should traverse. Congestion-aware routers
// (Phase 4) additionally read live link telemetry (queue depth/utilization)
// before choosing; ECMP (Phase 1) ignores it entirely, which is the point —
// it's the static baseline we measure the adaptive router against.
class Router {
public:
    virtual ~Router() = default;
    virtual std::vector<LinkId> route(const ClosTopology& topo, NodeId src, NodeId dst,
                                       FlowId flow_id) = 0;
};

}  // namespace fabric
