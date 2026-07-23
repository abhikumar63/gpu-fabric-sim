#include "scenario.hpp"

#include <algorithm>
#include <random>

namespace fabric {

std::vector<NodeId> cross_pod_ring(const ClosTopology& topo, uint32_t k) {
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

std::vector<ScenarioJobSpec> generate_scenario(const ClosTopology& topo, uint32_t k, int num_jobs,
                                                uint32_t seed) {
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

}  // namespace fabric