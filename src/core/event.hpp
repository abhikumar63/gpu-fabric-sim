#pragma once
#include <cstdint>
#include <functional>
#include <queue>
#include <vector>

namespace fabric {

using SimTime = double;  // seconds, virtual simulation clock
using FlowId = uint64_t;
using NodeId = uint32_t;
using LinkId = uint32_t;

enum class EventType {
    FlowArrival,   // a new flow enters the fabric at its source host
    HopStart,      // a flow begins transmission on a specific link
    HopComplete,   // a flow finishes transmission on a specific link, moves to next hop
    FlowComplete   // a flow has reached its destination
};

struct Event {
    SimTime time;
    EventType type;
    FlowId flow_id;
    LinkId link_id = 0;   // relevant for HopStart / HopComplete
    uint64_t seq = 0;     // tie-breaker for stable ordering at equal timestamps

    bool operator>(const Event& other) const {
        if (time != other.time) return time > other.time;
        return seq > other.seq;
    }
};

// Min-heap on (time, seq). Owns monotonic sequence numbering so that
// events scheduled at identical timestamps still resolve deterministically
// (critical for reproducible benchmark runs across seeds).
class EventQueue {
public:
    void push(SimTime time, EventType type, FlowId flow_id, LinkId link_id = 0) {
        heap_.push(Event{time, type, flow_id, link_id, next_seq_++});
    }

    bool empty() const { return heap_.empty(); }

    Event pop() {
        Event e = heap_.top();
        heap_.pop();
        return e;
    }

private:
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> heap_;
    uint64_t next_seq_ = 0;
};

}  // namespace fabric
