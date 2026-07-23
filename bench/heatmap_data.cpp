// Phase 6 support: dumps everything viz/heatmap.py needs to animate the
// fabric — the topology (node types/pods for layout) once, and the raw
// telemetry event log for BOTH routers on the SAME scenario/seed, so the
// heatmap can show ECMP's static hotspots side by side with the adaptive
// router draining them.
#include <iostream>

#include "flow/allreduce_pattern.hpp"
#include "flow/scenario.hpp"
#include "routing/congestion_router.hpp"
#include "routing/ecmp_router.hpp"
#include "sim/csv_writer.hpp"
#include "sim/simulator.hpp"
#include "sim/telemetry.hpp"
#include "topology/clos_generator.hpp"

using namespace fabric;

static void write_topology_csv(const ClosTopology& topo, const std::string& path) {
    CsvWriter csv(path, {"link_id", "src_id", "src_type", "src_pod", "dst_id", "dst_type",
                          "dst_pod"});
    auto type_name = [](NodeType t) {
        switch (t) {
            case NodeType::Host: return "host";
            case NodeType::Edge: return "edge";
            case NodeType::Aggregation: return "agg";
            case NodeType::Core: return "core";
        }
        return "unknown";
    };
    for (const auto& l : topo.links()) {
        const Node& s = topo.node(l.src);
        const Node& d = topo.node(l.dst);
        csv.row({std::to_string(l.id), std::to_string(s.id), type_name(s.type),
                 std::to_string(s.pod), std::to_string(d.id), type_name(d.type),
                 std::to_string(d.pod)});
    }
}

static void run_and_dump(Router& router, const std::vector<ScenarioJobSpec>& specs, uint32_t k,
                          const std::string& events_out_path) {
    ClosParams params;
    params.k = k;
    ClosTopology topo(params);
    Simulator sim(topo, router);
    Telemetry telemetry;
    sim.set_telemetry(&telemetry);

    std::vector<AllReduceJob> jobs;
    jobs.reserve(specs.size());
    for (size_t j = 0; j < specs.size(); ++j) {
        AllReduceJob job;
        job.job_base = static_cast<FlowId>(j) * 1'000'000ull;
        job.ring = specs[j].ring;
        job.total_bytes = specs[j].total_bytes;
        job.start_time = specs[j].start_time;
        jobs.push_back(job);
    }
    for (auto& job : jobs) {
        sim.add_completion_hook([&job](const Flow& completed, Simulator& s) {
            if (auto next = job.on_flow_complete(completed)) s.schedule_flow(std::move(*next));
        });
    }
    for (auto& job : jobs)
        for (auto& f : job.initial_flows()) sim.schedule_flow(std::move(f));

    sim.run();

    telemetry.write_csv(events_out_path);
    std::cout << "wrote " << events_out_path << " (sim duration "
              << sim.current_time() * 1000 << " ms)\n";
}

int main(int argc, char** argv) {
    const uint32_t k = 4;
    const int num_jobs = argc > 1 ? std::atoi(argv[1]) : 8;
    const uint32_t seed = argc > 2 ? static_cast<uint32_t>(std::atoi(argv[2])) : 0;

    ClosParams params;
    params.k = k;
    ClosTopology topo(params);
    write_topology_csv(topo, "results/phase6_topology.csv");

    auto specs = generate_scenario(topo, k, num_jobs, seed);

    EcmpRouter ecmp;
    run_and_dump(ecmp, specs, k, "results/phase6_events_ecmp.csv");

    CongestionRouter adaptive;
    run_and_dump(adaptive, specs, k, "results/phase6_events_adaptive.csv");

    return 0;
}