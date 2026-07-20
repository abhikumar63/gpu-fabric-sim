#include "allreduce_pattern.hpp"

namespace fabric {

std::vector<Flow> AllReduceJob::initial_flows() const {
    std::vector<Flow> flows;
    const uint32_t n = static_cast<uint32_t>(ring.size());
    const uint32_t steps = num_steps();
    if (n < 2) return flows;

    for (uint32_t idx = 0; idx < n; ++idx) {
        Flow f;
        f.id = encode(idx, 0);
        f.src = ring[idx];
        f.dst = ring[(idx + 1) % n];
        f.size_bytes = chunk_bytes();
        f.arrival_time = start_time;
        flows.push_back(std::move(f));
    }
    (void)steps;
    return flows;
}

std::optional<Flow> AllReduceJob::on_flow_complete(const Flow& completed) const {
    const uint32_t n = static_cast<uint32_t>(ring.size());
    const uint32_t steps = num_steps();
    if (n < 2 || !owns(completed.id)) return std::nullopt;

    uint64_t local = completed.id - job_base;
    uint32_t idx = static_cast<uint32_t>(local / steps);
    uint32_t step = static_cast<uint32_t>(local % steps);

    uint32_t next_idx = (idx + 1) % n;   // the receiver becomes the next sender
    uint32_t next_step = step + 1;
    if (next_step >= steps) return std::nullopt;  // chain finished

    Flow f;
    f.id = encode(next_idx, next_step);
    f.src = ring[next_idx];
    f.dst = ring[(next_idx + 1) % n];
    f.size_bytes = chunk_bytes();
    f.arrival_time = completed.completion_time;  // can't start until data arrived
    return f;
}

}  // namespace fabric
