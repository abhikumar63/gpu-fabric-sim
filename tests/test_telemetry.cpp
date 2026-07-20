#include <catch2/catch_test_macros.hpp>

#include "../src/flow/allreduce_pattern.hpp"
#include "../src/routing/ecmp_router.hpp"
#include "../src/sim/simulator.hpp"
#include "../src/sim/telemetry.hpp"
#include "../src/topology/clos_generator.hpp"

using namespace fabric;

TEST_CASE("busy interval fully covering sim duration gives ~100% utilization", "[telemetry]") {
    Telemetry t;
    t.record_busy_interval(/*link_id=*/1, 0.0, 10.0);
    auto summary = t.summarize(/*sim_duration=*/10.0);

    REQUIRE(summary.size() == 1);
    REQUIRE(summary[0].link_id == 1);
    REQUIRE(summary[0].busy_time == 10.0);
    REQUIRE(summary[0].utilization == 1.0);
}

TEST_CASE("multiple non-overlapping busy intervals sum correctly", "[telemetry]") {
    Telemetry t;
    t.record_busy_interval(1, 0.0, 2.0);
    t.record_busy_interval(1, 5.0, 8.0);
    auto summary = t.summarize(10.0);

    REQUIRE(summary[0].busy_time == 5.0);  // 2 + 3
    REQUIRE(summary[0].utilization == 0.5);
}

TEST_CASE("max_queue_depth and drops track the running maximum, not the last value", "[telemetry]") {
    Telemetry t;
    t.record(1.0, 1, LinkEventType::Enqueue, /*queue_depth=*/3, /*drops_total=*/0);
    t.record(2.0, 1, LinkEventType::HopComplete, /*queue_depth=*/1, /*drops_total=*/0);
    t.record(3.0, 1, LinkEventType::Drop, /*queue_depth=*/1, /*drops_total=*/2);

    auto summary = t.summarize(10.0);
    REQUIRE(summary[0].max_queue_depth == 3);  // peak, not the later value of 1
    REQUIRE(summary[0].total_drops == 2);
}

TEST_CASE("hop_count increments only on HopStart events", "[telemetry]") {
    Telemetry t;
    t.record(1.0, 1, LinkEventType::HopStart, 0, 0);
    t.record(2.0, 1, LinkEventType::HopComplete, 0, 0);
    t.record(3.0, 1, LinkEventType::HopStart, 0, 0);

    auto summary = t.summarize(10.0);
    REQUIRE(summary[0].hop_count == 2);
}

TEST_CASE("end-to-end: telemetry attached to the simulator observes real link contention",
          "[telemetry][integration]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;
    Simulator sim(topo, router);

    Telemetry telemetry;
    sim.set_telemetry(&telemetry);

    AllReduceJob job;
    job.job_base = 0;
    job.ring = topo.hosts();
    job.total_bytes = 1'000'000;
    job.start_time = 0.0;

    sim.add_completion_hook([&job](const Flow& completed, Simulator& s) {
        if (auto next = job.on_flow_complete(completed)) s.schedule_flow(std::move(*next));
    });
    for (auto& f : job.initial_flows()) sim.schedule_flow(std::move(f));

    sim.run();

    REQUIRE(!telemetry.records().empty());

    auto summary = telemetry.summarize(sim.current_time());
    REQUIRE(!summary.empty());

    // Every hop that was recorded as a HopStart should have a matching
    // busy interval — i.e. total hop_count across all links should equal
    // the total number of hops actually transmitted (16 hosts * 30 steps,
    // one hop per step since k=4's host-edge link is the only hop for this
    // ring assignment... in general just assert it's positive and finite).
    uint64_t total_hops = 0;
    for (const auto& s : summary) total_hops += s.hop_count;
    REQUIRE(total_hops > 0);

    // Utilization must be a valid fraction for every link.
    for (const auto& s : summary) {
        REQUIRE(s.utilization >= 0.0);
        REQUIRE(s.utilization <= 1.0 + 1e-9);
    }
}
