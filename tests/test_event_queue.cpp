#include <catch2/catch_test_macros.hpp>

#include "../src/core/event.hpp"

using namespace fabric;

TEST_CASE("events pop in time order", "[event_queue]") {
    EventQueue q;
    q.push(5.0, EventType::FlowArrival, 1);
    q.push(1.0, EventType::FlowArrival, 2);
    q.push(3.0, EventType::FlowArrival, 3);

    REQUIRE(q.pop().flow_id == 2);
    REQUIRE(q.pop().flow_id == 3);
    REQUIRE(q.pop().flow_id == 1);
    REQUIRE(q.empty());
}

TEST_CASE("equal timestamps resolve in insertion order (stable tie-break)", "[event_queue]") {
    EventQueue q;
    q.push(1.0, EventType::FlowArrival, 10);
    q.push(1.0, EventType::FlowArrival, 20);
    q.push(1.0, EventType::FlowArrival, 30);

    REQUIRE(q.pop().flow_id == 10);
    REQUIRE(q.pop().flow_id == 20);
    REQUIRE(q.pop().flow_id == 30);
}
