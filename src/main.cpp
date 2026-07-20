#include <algorithm>
#include <iostream>

#include "flow/allreduce_pattern.hpp"
#include "routing/ecmp_router.hpp"
#include "sim/csv_writer.hpp"
#include "sim/simulator.hpp"
#include "sim/telemetry.hpp"
#include "topology/clos_generator.hpp"

using namespace fabric;

int main() {
    ClosParams params;
    params.k = 4;  // 16 hosts, 20 switches — small enough to reason about by hand
    ClosTopology topo(params);

    std::cout << "Generated k=" << params.k << " fat-tree: " << topo.nodes().size()
              << " nodes, " << topo.links().size() << " directed links, " << topo.hosts().size()
              << " hosts\n";

    EcmpRouter router;
    Simulator sim(topo, router);

    Telemetry telemetry;
    sim.set_telemetry(&telemetry);

    // Phase 2 milestone: one ring all-reduce across all 16 hosts, 256MB
    // gradient payload — a realistic single-layer gradient sync size.
    AllReduceJob job;
    job.job_base = 0;
    job.ring = topo.hosts();  // ring order = host id order; fine for Phase 2
    job.total_bytes = 256ull * 1024 * 1024;
    job.start_time = 0.0;

    std::cout << "All-reduce job: " << job.ring.size() << " participants, "
              << job.num_steps() << " steps, " << job.chunk_bytes() << " bytes/chunk\n";

    // The dependency chain: every time a flow completes, ask the job if that
    // unlocks the next step for the node that just received data.
    sim.add_completion_hook([&job](const Flow& completed, Simulator& s) {
        if (auto next = job.on_flow_complete(completed)) {
            s.schedule_flow(std::move(*next));
        }
    });

    for (auto& f : job.initial_flows()) sim.schedule_flow(std::move(f));

    sim.run();

    // Collect per-flow stats and the job's overall completion time (the
    // latest completion among final-step flows).
    std::vector<double> fcts;
    SimTime job_completion = 0.0;
    int incomplete = 0;
    const uint32_t final_step = job.num_steps() - 1;

    CsvWriter csv("results/phase2_allreduce_ecmp.csv",
                   {"flow_id", "node_idx", "step", "src", "dst", "size_bytes", "arrival_time",
                    "completion_time", "fct_seconds"});

    for (const auto& [id, f] : sim.completed_flows()) {
        if (!job.owns(f.id)) continue;
        uint64_t local = f.id - job.job_base;
        uint32_t idx = static_cast<uint32_t>(local / job.num_steps());
        uint32_t step = static_cast<uint32_t>(local % job.num_steps());

        if (f.completion_time < 0) {
            incomplete++;
            continue;
        }
        double fct = f.completion_time - f.arrival_time;
        fcts.push_back(fct);
        if (step == final_step) job_completion = std::max(job_completion, f.completion_time);

        csv.row({std::to_string(f.id), std::to_string(idx), std::to_string(step),
                 std::to_string(f.src), std::to_string(f.dst), std::to_string(f.size_bytes),
                 std::to_string(f.arrival_time), std::to_string(f.completion_time),
                 std::to_string(fct)});
    }

    std::sort(fcts.begin(), fcts.end());
    std::cout << "Per-hop flows completed: " << fcts.size() << " / "
              << job.ring.size() * job.num_steps() << " (incomplete: " << incomplete << ")\n";
    if (!fcts.empty()) {
        auto pct = [&](double p) { return fcts[static_cast<size_t>(p * (fcts.size() - 1))]; };
        std::cout << "Per-hop FCT p50: " << pct(0.50) * 1000 << " ms\n";
        std::cout << "Per-hop FCT p99: " << pct(0.99) * 1000 << " ms\n";
    }
    std::cout << "All-reduce job completion time: " << job_completion * 1000 << " ms\n";
    std::cout << "Results written to results/phase2_allreduce_ecmp.csv\n";

    // Phase 3: telemetry output + hotspot surfacing.
    telemetry.write_csv("results/phase3_link_events.csv");
    telemetry.write_summary_csv("results/phase3_link_summary.csv", sim.current_time());

    auto summary = telemetry.summarize(sim.current_time());
    std::sort(summary.begin(), summary.end(),
              [](const LinkSummary& a, const LinkSummary& b) { return a.utilization > b.utilization; });

    std::cout << "\nTop 5 links by utilization (potential hotspots):\n";
    for (size_t i = 0; i < std::min<size_t>(5, summary.size()); ++i) {
        const auto& s = summary[i];
        const Link& l = topo.link(s.link_id);
        std::cout << "  link " << s.link_id << " (" << topo.node(l.src).label() << " -> "
                  << topo.node(l.dst).label() << "): utilization=" << (s.utilization * 100)
                  << "%, max_queue_depth=" << s.max_queue_depth << ", drops=" << s.total_drops
                  << ", hops=" << s.hop_count << "\n";
    }
    std::cout << "Telemetry written to results/phase3_link_events.csv and "
                 "results/phase3_link_summary.csv\n";

    return 0;
}
