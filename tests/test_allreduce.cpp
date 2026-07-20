#include <catch2/catch_test_macros.hpp>

#include "../src/flow/allreduce_pattern.hpp"
#include "../src/routing/ecmp_router.hpp"
#include "../src/sim/simulator.hpp"
#include "../src/topology/clos_generator.hpp"

using namespace fabric;

TEST_CASE("all-reduce job step/chunk math is correct", "[allreduce]") {
    AllReduceJob job;
    job.job_base = 0;
    job.ring = {0, 1, 2, 3};  // N=4
    job.total_bytes = 4000;
    job.start_time = 0.0;

    REQUIRE(job.num_steps() == 6);  // 2*(N-1)
    REQUIRE(job.chunk_bytes() == 1000);
}

TEST_CASE("initial flows are one per participant, step 0, no dependency", "[allreduce]") {
    AllReduceJob job;
    job.job_base = 0;
    job.ring = {10, 20, 30};
    job.total_bytes = 300;
    job.start_time = 5.0;

    auto flows = job.initial_flows();
    REQUIRE(flows.size() == 3);
    for (auto& f : flows) {
        REQUIRE(f.arrival_time == 5.0);
        REQUIRE(f.size_bytes == 100);
    }
    // ring[0]=10 sends to ring[1]=20
    REQUIRE(flows[0].src == 10);
    REQUIRE(flows[0].dst == 20);
    // ring[2]=30 wraps to ring[0]=10
    REQUIRE(flows[2].src == 30);
    REQUIRE(flows[2].dst == 10);
}

TEST_CASE("on_flow_complete chains correctly and terminates after num_steps", "[allreduce]") {
    AllReduceJob job;
    job.job_base = 100;
    job.ring = {0, 1, 2};  // N=3, num_steps = 4
    job.total_bytes = 300;
    job.start_time = 0.0;

    Flow step0;
    step0.id = job.encode(0, 0);  // ring[0] -> ring[1], step 0
    step0.completion_time = 1.0;

    auto next = job.on_flow_complete(step0);
    REQUIRE(next.has_value());
    REQUIRE(next->id == job.encode(1, 1));  // receiver (idx 1) becomes next sender
    REQUIRE(next->src == job.ring[1]);
    REQUIRE(next->arrival_time == 1.0);  // gated on the completion time

    // Walk the chain to its end: num_steps = 4, so step indices 0..3 exist;
    // completing step 3 should NOT produce a next flow.
    Flow last;
    last.id = job.encode(2, 3);
    last.completion_time = 9.0;
    REQUIRE_FALSE(job.on_flow_complete(last).has_value());
}

TEST_CASE("on_flow_complete ignores flows it doesn't own", "[allreduce]") {
    AllReduceJob job;
    job.job_base = 1000;
    job.ring = {0, 1, 2};
    job.total_bytes = 300;
    job.start_time = 0.0;

    Flow foreign;
    foreign.id = 5;  // outside [1000, 1000 + 3*4)
    foreign.completion_time = 1.0;
    REQUIRE_FALSE(job.on_flow_complete(foreign).has_value());
}

TEST_CASE("end-to-end: ring all-reduce over a small fat-tree completes every step", "[allreduce][integration]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;
    Simulator sim(topo, router);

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

    size_t completed = 0;
    for (const auto& [id, f] : sim.completed_flows()) {
        if (job.owns(f.id) && f.completion_time >= 0) completed++;
    }
    REQUIRE(completed == job.ring.size() * job.num_steps());
}
