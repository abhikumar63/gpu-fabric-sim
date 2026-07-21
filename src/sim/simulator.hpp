#pragma once
#include <functional>
#include <unordered_map>
#include <vector>

#include "../core/event.hpp"
#include "../flow/flow.hpp"
#include "../routing/router.hpp"
#include "../topology/clos_generator.hpp"
#include "telemetry.hpp"

namespace fabric {

// Phase 1 link model: FIFO, single flow transmitting at a time per link
// (exclusive bandwidth, not max-min fair sharing across concurrent flows).
// This is a deliberate simplification to get a correct, testable event loop
// first. It's sufficient to prove routing/topology plumbing and produces
// real queueing delay under contention, but it is NOT the realistic model
// for incast congestion — real concurrent flows share link bandwidth
// (processor-sharing / max-min fair). Tracked in docs/architecture.md as a
// follow-up; the Phase 4 A/B comparison is still apples-to-apples because
// both routers run under the identical link model.
//
// Routing is decided PER HOP (see Router::next_hop), not once at flow
// arrival — this is what lets a congestion-aware router respond to
// conditions that changed after a flow started.
class Simulator {
public:
    Simulator(ClosTopology& topo, Router& router) : topo_(topo), router_(router) {}

    void schedule_flow(Flow flow);
    void run();

    const std::unordered_map<FlowId, Flow>& completed_flows() const { return flows_; }

    // Called with every flow immediately after it completes (reached dst).
    // Traffic patterns with inter-step dependencies (e.g. ring all-reduce:
    // node can't send step s+1 until it's received step s) register a hook
    // here and call schedule_flow() on the next flow in the chain, using the
    // completed flow's completion_time as the new flow's arrival_time. Keeps
    // Simulator itself pattern-agnostic — it only knows about topology,
    // routing, and event ordering.
    using CompletionHook = std::function<void(const Flow&, Simulator&)>;
    void add_completion_hook(CompletionHook hook) { completion_hooks_.push_back(std::move(hook)); }

    // Optional. If set, the simulator reports every link state change
    // (transmission start/end, enqueue, drop) to it. Not owned — caller
    // keeps the Telemetry alive for the Simulator's lifetime.
    void set_telemetry(Telemetry* telemetry) { telemetry_ = telemetry; }

    SimTime current_time() const { return now_; }

private:
    void handle_flow_arrival(FlowId id);
    void handle_hop_complete(FlowId id, LinkId link_id);
    void start_transmission(Flow& f, Link& link, SimTime now);
    // Ask the router for the next link from f's current_node and either
    // start transmitting immediately or queue behind whatever's already
    // using that link. Called at flow arrival and after every hop completes.
    void try_advance(FlowId id);

    ClosTopology& topo_;
    Router& router_;
    EventQueue queue_;
    SimTime now_ = 0.0;
    std::unordered_map<FlowId, Flow> flows_;
    std::vector<CompletionHook> completion_hooks_;
    Telemetry* telemetry_ = nullptr;
};

}  // namespace fabric
