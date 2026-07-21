#include "simulator.hpp"

namespace fabric {

void Simulator::schedule_flow(Flow flow) {
    SimTime t = flow.arrival_time;
    FlowId id = flow.id;
    flow.current_node = flow.src;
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
                // Not used as queued events: HopStart is synchronous inside
                // try_advance, and FlowComplete is recorded directly in
                // handle_hop_complete once current_node reaches dst. Kept in
                // the enum for potential Phase 6 telemetry hooks.
                break;
        }
    }
}

void Simulator::handle_flow_arrival(FlowId id) {
    try_advance(id);
}

void Simulator::try_advance(FlowId id) {
    Flow& f = flows_.at(id);
    if (f.current_node == f.dst) {
        // Shouldn't normally be reached here (handle_hop_complete catches
        // arrival directly), but keep it safe if a hook re-triggers a
        // same-node flow.
        f.completion_time = now_;
        return;
    }

    auto next_link_opt = router_.next_hop(topo_, f.current_node, f.dst, id, now_);
    if (!next_link_opt) {
        // No forward-progress link found — leave the flow incomplete
        // (completion_time stays -1). Shouldn't happen on a connected
        // fat-tree; surfaced as incomplete rather than crashing so a
        // malformed topology shows up as a benchmark anomaly, not a segfault.
        return;
    }
    LinkId lid = *next_link_opt;
    Link& link = topo_.link(lid);

    if (link.busy_until <= now_) {
        start_transmission(f, link, now_);
    } else {
        if (link.queue.size() >= link.queue_capacity) {
            link.drops++;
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

    f.current_node = link.dst;

    if (f.current_node == f.dst) {
        f.completion_time = now_;
        // Copy before invoking hooks: a hook may call schedule_flow(),
        // which inserts into flows_. unordered_map insertion never
        // invalidates references to *other* existing elements, but taking a
        // copy here avoids relying on that subtlety.
        Flow completed_copy = f;
        for (auto& hook : completion_hooks_) hook(completed_copy, *this);
    } else {
        try_advance(id);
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
