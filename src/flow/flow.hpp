#pragma once
#include "../core/event.hpp"

namespace fabric {

struct Flow {
    FlowId id;
    NodeId src;
    NodeId dst;
    uint64_t size_bytes;
    SimTime arrival_time;

    // Routing is now decided hop-by-hop at simulation time (see Router::next_hop),
    // not precomputed as a full path. current_node tracks progress; the
    // Simulator sets it to src on arrival and to each link's dst as hops
    // complete. This is what allows a congestion-aware router to make a
    // genuinely different decision for the same flow's later hops based on
    // conditions that changed after the flow started — real mid-flight
    // adaptivity, not a label on a precomputed path.
    NodeId current_node = 0;

    SimTime start_time = -1;
    SimTime completion_time = -1;
};

}  // namespace fabric
