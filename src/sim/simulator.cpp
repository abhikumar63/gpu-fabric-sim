#include "simulator.hpp"

namespace fabric {

void Simulator::schedule_flow(Flow flow) {
    SimTime t = flow.arrival_time;
    FlowId id = flow.id;
    flows_[id] = std::move(flow);
    queue_.push(t, EventType::FlowArrival, id);
}

void Simulator::run() {
    while (!queue_.empty()) {
        Event e = queue_.pop();
        now_ = e.time;
        switch (e.type) {
            case EventType::FlowArrival:
                handle_flow_arrival(e.flow_id);
                break;
            case EventType::HopComplete:
                handle_hop_complete(e.flow_id, e.link_id);
                break;
            case EventType::HopStart:
            case EventType::FlowComplete:
                // Not used as queued events in the Phase 1 model: HopStart is
                // synchronous inside try_start_hop, and FlowComplete is
                // recorded directly in handle_hop_complete once the last hop
                // finishes. Kept in the enum for Phase 3+ telemetry hooks.
                break;
        }
    }
}

void Simulator::handle_flow_arrival(FlowId id) {
    Flow& f = flows_.at(id);
    f.path = router_.route(topo_, f.src, f.dst, id);
    f.hop_index = 0;
    if (f.path.empty()) {
        // No path found (disconnected src/dst) — mark failed by leaving
        // completion_time at -1. Shouldn't happen on a well-formed fat-tree.
        return;
    }
    try_start_hop(id);
}

void Simulator::try_start_hop(FlowId id) {
    Flow& f = flows_.at(id);
    LinkId lid = f.path[f.hop_index];
    Link& link = topo_.link(lid);

    if (link.busy_until <= now_) {
        start_transmission(f, link, now_);
    } else {
        if (link.queue.size() >= link.queue_capacity) {
            link.drops++;
            // Phase 1: dropped flows are left incomplete rather than
            // retried/retransmitted. Retransmission modeling is a Phase 3+
            // concern once we're tracking loss-driven behavior deliberately.
            if (telemetry_) {
                telemetry_->record(now_, lid, LinkEventType::Drop,
                                    static_cast<uint32_t>(link.queue.size()), link.drops);
            }
            return;
        }
        link.queue.push_back(id);
        if (telemetry_) {
            telemetry_->record(now_, lid, LinkEventType::Enqueue,
                                static_cast<uint32_t>(link.queue.size()), link.drops);
        }
    }
}

void Simulator::start_transmission(Flow& f, Link& link, SimTime now) {
    if (f.start_time < 0) f.start_time = now;
    SimTime finish = now + link.transmit_seconds(f.size_bytes);
    link.busy_until = finish;
    queue_.push(finish, EventType::HopComplete, f.id, link.id);

    if (telemetry_) {
        telemetry_->record(now, link.id, LinkEventType::HopStart,
                            static_cast<uint32_t>(link.queue.size()), link.drops);
        telemetry_->record_busy_interval(link.id, now, finish);
    }
}

void Simulator::handle_hop_complete(FlowId id, LinkId link_id) {
    Flow& f = flows_.at(id);
    Link& link = topo_.link(link_id);

    f.hop_index++;
    if (f.hop_index >= f.path.size()) {
        f.completion_time = now_;
        // Copy the completed flow before invoking hooks: a hook may call
        // schedule_flow(), which inserts into flows_. unordered_map
        // insertion never invalidates references to *other* existing
        // elements, but taking a copy here avoids relying on that subtlety.
        Flow completed_copy = f;
        for (auto& hook : completion_hooks_) hook(completed_copy, *this);
    } else {
        try_start_hop(id);
    }

    // Free the link for the next queued flow, if any.
    if (!link.queue.empty()) {
        FlowId next_id = link.queue.front();
        link.queue.pop_front();
        Flow& next_f = flows_.at(next_id);
        start_transmission(next_f, link, now_);
    }

    if (telemetry_) {
        telemetry_->record(now_, link_id, LinkEventType::HopComplete,
                            static_cast<uint32_t>(link.queue.size()), link.drops);
    }
}

}  // namespace fabric
