#include "telemetry.hpp"

#include <algorithm>

#include "csv_writer.hpp"

namespace fabric {

void Telemetry::record(SimTime time, LinkId link_id, LinkEventType type, uint32_t queue_depth,
                        uint64_t drops_total) {
    records_.push_back(TelemetryRecord{time, link_id, type, queue_depth, drops_total});

    auto& mq = max_queue_depth_[link_id];
    mq = std::max(mq, queue_depth);

    auto& dt = drops_total_[link_id];
    dt = std::max(dt, drops_total);

    if (type == LinkEventType::HopStart) hop_counts_[link_id]++;
}

void Telemetry::record_busy_interval(LinkId link_id, SimTime start, SimTime end) {
    busy_intervals_[link_id].push_back({start, end});
}

std::vector<LinkSummary> Telemetry::summarize(SimTime sim_duration) const {
    std::vector<LinkId> all_links;
    for (auto& [id, _] : busy_intervals_) all_links.push_back(id);
    for (auto& [id, _] : max_queue_depth_) {
        if (std::find(all_links.begin(), all_links.end(), id) == all_links.end())
            all_links.push_back(id);
    }
    std::sort(all_links.begin(), all_links.end());

    std::vector<LinkSummary> out;
    out.reserve(all_links.size());
    for (LinkId id : all_links) {
        LinkSummary s;
        s.link_id = id;

        auto it = busy_intervals_.find(id);
        if (it != busy_intervals_.end()) {
            for (auto& [start, end] : it->second) s.busy_time += (end - start);
        }
        s.utilization = sim_duration > 0 ? s.busy_time / sim_duration : 0.0;

        auto mq_it = max_queue_depth_.find(id);
        s.max_queue_depth = mq_it != max_queue_depth_.end() ? mq_it->second : 0;

        auto dt_it = drops_total_.find(id);
        s.total_drops = dt_it != drops_total_.end() ? dt_it->second : 0;

        auto hc_it = hop_counts_.find(id);
        s.hop_count = hc_it != hop_counts_.end() ? hc_it->second : 0;

        out.push_back(s);
    }
    return out;
}

void Telemetry::write_csv(const std::string& path) const {
    CsvWriter csv(path, {"time", "link_id", "event_type", "queue_depth", "drops_total"});
    for (const auto& r : records_) {
        csv.row({std::to_string(r.time), std::to_string(r.link_id), to_string(r.type),
                 std::to_string(r.queue_depth), std::to_string(r.drops_total)});
    }
}

void Telemetry::write_summary_csv(const std::string& path, SimTime sim_duration) const {
    CsvWriter csv(path, {"link_id", "busy_time", "utilization", "max_queue_depth", "total_drops",
                          "hop_count"});
    for (const auto& s : summarize(sim_duration)) {
        csv.row({std::to_string(s.link_id), std::to_string(s.busy_time),
                 std::to_string(s.utilization), std::to_string(s.max_queue_depth),
                 std::to_string(s.total_drops), std::to_string(s.hop_count)});
    }
}

}  // namespace fabric
