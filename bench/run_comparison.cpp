// Phase 4 A/B benchmark: static ECMP vs the adaptive congestion-aware
// router, on identical randomized concurrent-all-reduce scenarios, across
// multiple seeds. This is the artifact that produces the project's
// headline number — see docs/architecture.md for why a single ring
// all-reduce (Phase 2/3) doesn't produce contention and why this harness
// instead runs several concurrent, cross-pod-interleaved all-reduce jobs.
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <vector>

#include "flow/allreduce_pattern.hpp"
#include "routing/congestion_router.hpp"
#include "routing/ecmp_router.hpp"
#include "sim/csv_writer.hpp"
#include "sim/simulator.hpp"
#include "sim/telemetry.hpp"
#include "topology/clos_generator.hpp"

using namespace fabric;

struct ScenarioJobSpec {
    std::vector<NodeId> ring;
    uint64_t total_bytes;
    SimTime start_time;
};

// Cross-pod interleaved ring: consecutive ring hops alternate pods, which
// forces inter-pod (core-crossing) traffic instead of traffic that stays
// inside one pod's edge-agg mesh. This is what actually produces multi-path
// contention for ECMP vs adaptive to differ on (see Phase 3 finding).
static std::vector<NodeId> cross_pod_ring(const ClosTopology& topo, uint32_t k) {
    auto hosts = topo.hosts();
    uint32_t per_pod = k / 2 * (k / 2);  // hosts per pod for this generator's wiring
    std::vector<NodeId> ring;
    for (uint32_t slot = 0; slot < per_pod; ++slot) {
        for (uint32_t pod = 0; pod < k; ++pod) {
            ring.push_back(hosts[pod * per_pod + slot]);
        }
    }
    return ring;
}

static std::vector<ScenarioJobSpec> generate_scenario(const ClosTopology& topo, uint32_t k,
                                                        int num_jobs, uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<uint64_t> size_dist(8ull * 1024 * 1024, 64ull * 1024 * 1024);
    std::uniform_real_distribution<double> jitter(0.0, 0.0005);  // up to 0.5ms stagger

    auto base_ring = cross_pod_ring(topo, k);

    std::vector<ScenarioJobSpec> jobs;
    for (int j = 0; j < num_jobs; ++j) {
        ScenarioJobSpec spec;
        spec.ring = base_ring;
        std::shuffle(spec.ring.begin(), spec.ring.end(), rng);
        spec.total_bytes = size_dist(rng);
        spec.start_time = jitter(rng);
        jobs.push_back(spec);
    }
    return jobs;
}

struct RunResult {
    double p50_fct = 0, p99_fct = 0;
    double max_job_completion = 0;
    double mean_link_utilization = 0;
    uint32_t max_queue_depth = 0;
};

static RunResult run_once(Router& router, const std::vector<ScenarioJobSpec>& specs, uint32_t k) {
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

    RunResult result;
    std::vector<double> fcts;
    std::vector<double> job_completions(jobs.size(), 0.0);

    for (const auto& [id, f] : sim.completed_flows()) {
        if (f.completion_time < 0) continue;
        for (size_t j = 0; j < jobs.size(); ++j) {
            if (!jobs[j].owns(f.id)) continue;
            fcts.push_back(f.completion_time - f.arrival_time);
            uint64_t local = f.id - jobs[j].job_base;
            uint32_t step = static_cast<uint32_t>(local % jobs[j].num_steps());
            if (step == jobs[j].num_steps() - 1) {
                job_completions[j] = std::max(job_completions[j], f.completion_time);
            }
            break;
        }
    }

    std::sort(fcts.begin(), fcts.end());
    if (!fcts.empty()) {
        result.p50_fct = fcts[static_cast<size_t>(0.50 * (fcts.size() - 1))];
        result.p99_fct = fcts[static_cast<size_t>(0.99 * (fcts.size() - 1))];
    }
    result.max_job_completion = *std::max_element(job_completions.begin(), job_completions.end());

    auto summary = telemetry.summarize(sim.current_time());
    double util_sum = 0;
    uint32_t max_q = 0;
    for (auto& s : summary) {
        util_sum += s.utilization;
        max_q = std::max(max_q, s.max_queue_depth);
    }
    result.mean_link_utilization = summary.empty() ? 0 : util_sum / summary.size();
    result.max_queue_depth = max_q;

    return result;
}

static double mean(const std::vector<double>& v) {
    if (v.empty()) return 0;
    double s = 0;
    for (double x : v) s += x;
    return s / v.size();
}

static double stddev(const std::vector<double>& v, double m) {
    if (v.size() < 2) return 0;
    double s = 0;
    for (double x : v) s += (x - m) * (x - m);
    return std::sqrt(s / (v.size() - 1));
}

int main(int argc, char** argv) {
    const uint32_t k = 4;
    const int num_jobs = argc > 1 ? std::atoi(argv[1]) : 8;
    const int num_seeds = argc > 2 ? std::atoi(argv[2]) : 30;

    ClosParams probe_params;
    probe_params.k = k;
    ClosTopology probe_topo(probe_params);  // just for scenario generation

    CsvWriter csv("results/phase4_comparison.csv",
                   {"seed", "router", "p50_fct_ms", "p99_fct_ms", "max_job_completion_ms",
                    "mean_link_utilization", "max_queue_depth"});

    std::vector<double> ecmp_p99, adaptive_p99, ecmp_job, adaptive_job;

    for (int seed = 0; seed < num_seeds; ++seed) {
        auto specs = generate_scenario(probe_topo, k, num_jobs, static_cast<uint32_t>(seed));

        EcmpRouter ecmp;
        CongestionRouter adaptive;
        RunResult r_ecmp = run_once(ecmp, specs, k);
        RunResult r_adaptive = run_once(adaptive, specs, k);

        csv.row({std::to_string(seed), "ecmp", std::to_string(r_ecmp.p50_fct * 1000),
                 std::to_string(r_ecmp.p99_fct * 1000),
                 std::to_string(r_ecmp.max_job_completion * 1000),
                 std::to_string(r_ecmp.mean_link_utilization),
                 std::to_string(r_ecmp.max_queue_depth)});
        csv.row({std::to_string(seed), "adaptive", std::to_string(r_adaptive.p50_fct * 1000),
                 std::to_string(r_adaptive.p99_fct * 1000),
                 std::to_string(r_adaptive.max_job_completion * 1000),
                 std::to_string(r_adaptive.mean_link_utilization),
                 std::to_string(r_adaptive.max_queue_depth)});

        ecmp_p99.push_back(r_ecmp.p99_fct * 1000);
        adaptive_p99.push_back(r_adaptive.p99_fct * 1000);
        ecmp_job.push_back(r_ecmp.max_job_completion * 1000);
        adaptive_job.push_back(r_adaptive.max_job_completion * 1000);
    }

    double ecmp_p99_mean = mean(ecmp_p99), adaptive_p99_mean = mean(adaptive_p99);
    double ecmp_job_mean = mean(ecmp_job), adaptive_job_mean = mean(adaptive_job);

    std::cout << "=== Phase 4: ECMP vs Adaptive Congestion Router ===\n";
    std::cout << "Scenario: k=" << k << " fat-tree, " << num_jobs
              << " concurrent cross-pod all-reduce jobs, " << num_seeds << " seeds\n\n";

    std::cout << "Per-hop FCT p99 (ms): ECMP mean=" << ecmp_p99_mean
              << " (stddev=" << stddev(ecmp_p99, ecmp_p99_mean) << ")"
              << "  Adaptive mean=" << adaptive_p99_mean
              << " (stddev=" << stddev(adaptive_p99, adaptive_p99_mean) << ")\n";
    std::cout << "  -> reduction: " << (1.0 - adaptive_p99_mean / ecmp_p99_mean) * 100 << "%\n\n";

    std::cout << "Max job completion time (ms): ECMP mean=" << ecmp_job_mean
              << " (stddev=" << stddev(ecmp_job, ecmp_job_mean) << ")"
              << "  Adaptive mean=" << adaptive_job_mean
              << " (stddev=" << stddev(adaptive_job, adaptive_job_mean) << ")\n";
    std::cout << "  -> reduction: " << (1.0 - adaptive_job_mean / ecmp_job_mean) * 100 << "%\n\n";

    int wins = 0;
    for (int i = 0; i < num_seeds; ++i) {
        if (adaptive_p99[i] < ecmp_p99[i]) wins++;
    }
    std::cout << "Adaptive beat ECMP on p99 FCT in " << wins << "/" << num_seeds << " seeds\n";
    std::cout << "Per-seed results written to results/phase4_comparison.csv\n";

    return 0;
}
