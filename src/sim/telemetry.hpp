#pragma once
#include <string>
#include <unordered_map>
#include <vector>

#include "../core/event.hpp"

namespace fabric {

enum class LinkEventType { HopStart, HopComplete, Enqueue, Drop };

inline const char* to_string(LinkEventType t) {
    switch (t) {
        case LinkEventType::HopStart: return "hop_start";
        case LinkEventType::HopComplete: return "hop_complete";
        case LinkEventType::Enqueue: return "enqueue";
        case LinkEventType::Drop: return "drop";
    }
    return "unknown";
}

struct TelemetryRecord {
    SimTime time;
    LinkId link_id;
    LinkEventType type;
    uint32_t queue_depth;  // queue depth immediately after this event
    uint64_t drops_total;  // cumulative drops on this link after this event
};

struct LinkSummary {
    LinkId link_id;
    double busy_time = 0.0;
    double utilization = 0.0;  // busy_time / sim_duration
    uint32_t max_queue_depth = 0;
    uint64_t total_drops = 0;
    uint64_t hop_count = 0;  // flows transmitted on this link
};

// Records link-level state changes as the simulator emits them. This is
// intentionally a passive recorder, not something the Simulator depends on
// — Simulator holds an optional Telemetry* and calls into it at the points
// where link state actually changes (see simulator.cpp). Congestion
// detection (Phase 4) reads LinkSummary / the live queue-depth signal from
// here rather than reaching into Link internals directly.
class Telemetry {
public:
    void record(SimTime time, LinkId link_id, LinkEventType type, uint32_t queue_depth,
                uint64_t drops_total);
    void record_busy_interval(LinkId link_id, SimTime start, SimTime end);

    const std::vector<TelemetryRecord>& records() const { return records_; }

    std::vector<LinkSummary> summarize(SimTime sim_duration) const;

    void write_csv(const std::string& path) const;
    void write_summary_csv(const std::string& path, SimTime sim_duration) const;

private:
    std::vector<TelemetryRecord> records_;
    std::unordered_map<LinkId, std::vector<std::pair<SimTime, SimTime>>> busy_intervals_;
    std::unordered_map<LinkId, uint32_t> max_queue_depth_;
    std::unordered_map<LinkId, uint64_t> drops_total_;
    std::unordered_map<LinkId, uint64_t> hop_counts_;
};

}  // namespace fabric
