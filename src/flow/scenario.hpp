#pragma once
#include <cstdint>
#include <vector>

#include "../core/event.hpp"
#include "../topology/clos_generator.hpp"

namespace fabric {

struct ScenarioJobSpec {
    std::vector<NodeId> ring;
    uint64_t total_bytes;
    SimTime start_time;
};

// Cross-pod interleaved ring: consecutive ring hops alternate pods, which
// forces inter-pod (core-crossing) traffic instead of traffic that stays
// inside one pod's edge-agg mesh. This is what actually produces multi-path
// contention for ECMP vs adaptive to differ on (see docs/architecture.md,
// Phase 3 finding: a naive same-pod-first ring produces zero contention).
std::vector<NodeId> cross_pod_ring(const ClosTopology& topo, uint32_t k);

// Generates num_jobs concurrent all-reduce job specs sharing one fabric:
// each is the cross-pod ring shuffled, with a randomized payload size and a
// small randomized start-time stagger. Deterministic given the same seed —
// this is what lets the A/B benchmark and the heatmap dump run the exact
// same scenario under different routers.
std::vector<ScenarioJobSpec> generate_scenario(const ClosTopology& topo, uint32_t k, int num_jobs,
                                                uint32_t seed);

}  // namespace fabric