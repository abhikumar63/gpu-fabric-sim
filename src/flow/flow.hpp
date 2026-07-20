#pragma once
#include <vector>

#include "../core/event.hpp"

namespace fabric {

struct Flow {
    FlowId id;
    NodeId src;
    NodeId dst;
    uint64_t size_bytes;
    SimTime arrival_time;

    std::vector<LinkId> path;   // resolved by the router at arrival time
    size_t hop_index = 0;       // current position along path during simulation

    SimTime start_time = -1;
    SimTime completion_time = -1;
};

}  // namespace fabric
