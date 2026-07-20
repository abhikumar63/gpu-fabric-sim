#pragma once
#include <optional>
#include <vector>

#include "../core/event.hpp"
#include "flow.hpp"

namespace fabric {

// Ring all-reduce traffic pattern. For N participating hosts arranged in a
// ring, gradient data is split into N chunks and moved in 2*(N-1) steps
// (N-1 reduce-scatter + N-1 all-gather), each step: every node sends one
// chunk to its ring-successor.
//
// Dependency (this is the part that makes it a real traffic *pattern* and
// not just N*(2N-2) independent flows): node i's send at step s (s>=1)
// cannot start until node i has finished RECEIVING at step s-1 — it needs
// that data before it can forward the next chunk. Step-0 sends have no
// dependency; they start at the job's start_time.
//
// FlowIds for this job occupy the contiguous range
// [job_base, job_base + ring.size() * num_steps()). Callers must assign
// non-overlapping job_base values when running multiple concurrent jobs.
struct AllReduceJob {
    FlowId job_base;
    std::vector<NodeId> ring;
    uint64_t total_bytes;
    SimTime start_time;

    uint32_t num_steps() const {
        return ring.size() < 2 ? 0 : 2 * (static_cast<uint32_t>(ring.size()) - 1);
    }
    uint64_t chunk_bytes() const { return ring.empty() ? 0 : total_bytes / ring.size(); }

    // Deterministic id for "the flow sent by ring[idx] at logical step".
    FlowId encode(uint32_t idx, uint32_t step) const {
        return job_base + static_cast<FlowId>(idx) * num_steps() + step;
    }

    // True if flow_id falls within this job's id range.
    bool owns(FlowId flow_id) const {
        uint64_t span = static_cast<uint64_t>(ring.size()) * num_steps();
        return flow_id >= job_base && flow_id < job_base + span;
    }

    // The N step-0 flows that kick the job off. Caller schedules these
    // directly via Simulator::schedule_flow.
    std::vector<Flow> initial_flows() const;

    // Given a flow owned by this job that just completed, returns the next
    // flow in the dependency chain, if the completion unlocks one (nullopt
    // if this was the job's final step for that chain).
    std::optional<Flow> on_flow_complete(const Flow& completed) const;
};

}  // namespace fabric
