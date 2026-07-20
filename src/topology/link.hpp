#pragma once
#include <deque>

#include "../core/event.hpp"

namespace fabric {

// A directed link. Fat-tree links are modeled as a pair of directed Links
// (one per direction) so up/down traffic never share queue state.
struct Link {
    LinkId id;
    NodeId src;
    NodeId dst;
    double bandwidth_bps;     // bits per second
    double prop_delay_sec;    // one-way propagation delay
    uint32_t queue_capacity;  // max in-flight+queued flows before we count a drop

    // Mutable simulation state — lives here for Phase 1 simplicity.
    // Phase 3 telemetry will read this; Phase 4 congestion router will read
    // the derived utilization/queue-depth signal rather than these raw fields.
    SimTime busy_until = 0.0;
    std::deque<FlowId> queue;  // FIFO of flows waiting to transmit on this link
    uint64_t drops = 0;

    double transmit_seconds(uint64_t bytes) const {
        return (static_cast<double>(bytes) * 8.0) / bandwidth_bps + prop_delay_sec;
    }
};

}  // namespace fabric
