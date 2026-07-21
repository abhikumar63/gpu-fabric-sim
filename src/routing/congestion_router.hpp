#pragma once
#include <unordered_map>

#include "router.hpp"

namespace fabric {

// Adaptive congestion-aware routing. Same shortest-path candidate set as
// EcmpRouter at every hop, but instead of a blind hash, picks the
// least-loaded candidate using LIVE link state (queue length + whether the
// link is currently transmitting) read directly off the topology's Link
// objects at decision time. Ties broken by the same hash as ECMP, for
// determinism and to avoid every flow herding onto one link when several
// candidates are equally idle.
//
// Known simplification (flagged, not hidden): this router has perfect,
// zero-latency visibility into link state. Real telemetry has propagation
// delay, which dampens how quickly a control loop can react — modeling that
// delay is a natural extension, not done here. The comparison against ECMP
// is still fair because ECMP gets the same instantaneous-information
// advantage; the point is isolating "does using load information at all
// help", not "how well does it work under realistic telemetry lag".
class CongestionRouter : public Router {
public:
    std::optional<LinkId> next_hop(const ClosTopology& topo, NodeId current_node, NodeId dst,
                                    FlowId flow_id, SimTime now) override;

private:
    const std::vector<int>& dist_to(const ClosTopology& topo, NodeId dst);
    std::unordered_map<NodeId, std::vector<int>> dist_cache_;
};

}  // namespace fabric
