#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "../src/rdma/verbs_model.hpp"

using namespace fabric::rdma;

TEST_CASE("QP state transitions must follow RESET->INIT->RTR->RTS in order", "[rdma]") {
    QueuePair qp(1, 100e9, 500e-9);

    REQUIRE(qp.state() == QPState::Reset);
    REQUIRE_FALSE(qp.transition(QPState::RTR));   // illegal: skips Init
    REQUIRE_FALSE(qp.transition(QPState::RTS));   // illegal: skips Init and RTR
    REQUIRE(qp.state() == QPState::Reset);         // illegal attempts don't change state

    REQUIRE(qp.transition(QPState::Init));
    REQUIRE(qp.state() == QPState::Init);
    REQUIRE_FALSE(qp.transition(QPState::RTS));   // illegal: skips RTR
    REQUIRE(qp.transition(QPState::RTR));
    REQUIRE(qp.transition(QPState::RTS));
    REQUIRE(qp.state() == QPState::RTS);
}

TEST_CASE("post_write fails before the QP reaches RTS", "[rdma]") {
    QueuePair qp(1, 100e9, 500e-9);
    MemoryRegion mr{0x1000, 4096, 1, 2};

    auto wc = qp.post_write(mr, 0x2000, mr.rkey, 4096);
    REQUIRE_FALSE(wc.success);
    REQUIRE(wc.latency_seconds == 0.0);

    qp.transition(QPState::Init);
    wc = qp.post_write(mr, 0x2000, mr.rkey, 4096);
    REQUIRE_FALSE(wc.success);  // still not RTS
}

TEST_CASE("post_write succeeds at RTS with latency = payload/bandwidth + link latency", "[rdma]") {
    double bw = 100e9, link_latency = 500e-9;
    QueuePair qp(1, bw, link_latency);
    qp.transition(QPState::Init);
    qp.transition(QPState::RTR);
    qp.transition(QPState::RTS);

    MemoryRegion mr{0x1000, 4096, 1, 2};
    uint32_t length = 4096;
    auto wc = qp.post_write(mr, 0x2000, mr.rkey, length);

    REQUIRE(wc.success);
    REQUIRE(wc.bytes_transferred == length);
    double expected = (static_cast<double>(length) * 8.0) / bw + link_latency;
    REQUIRE(wc.latency_seconds == Catch::Approx(expected));
}

TEST_CASE("modeled TCP transfer always costs more than RDMA WRITE for the same size", "[rdma]") {
    double bw = 100e9, link_latency = 500e-9;
    QueuePair qp(1, bw, link_latency);
    qp.transition(QPState::Init);
    qp.transition(QPState::RTR);
    qp.transition(QPState::RTS);
    MemoryRegion mr{0x1000, 1 << 20, 1, 2};

    for (uint32_t size : {64u, 4096u, 1u << 20}) {
        auto wc = qp.post_write(mr, 0x2000, mr.rkey, size);
        double tcp = modeled_tcp_transfer_seconds(size, bw, link_latency);
        REQUIRE(tcp > wc.latency_seconds);
    }
}

TEST_CASE("relative TCP overhead shrinks as message size grows", "[rdma]") {
    double bw = 100e9, link_latency = 500e-9;
    QueuePair qp(1, bw, link_latency);
    qp.transition(QPState::Init);
    qp.transition(QPState::RTR);
    qp.transition(QPState::RTS);
    MemoryRegion mr{0x1000, 16u << 20, 1, 2};

    auto relative_overhead = [&](uint32_t size) {
        auto wc = qp.post_write(mr, 0x2000, mr.rkey, size);
        double tcp = modeled_tcp_transfer_seconds(size, bw, link_latency);
        return (tcp - wc.latency_seconds) / tcp;
    };

    double small = relative_overhead(64);        // 64B
    double medium = relative_overhead(1 << 16);   // 64KB
    double large = relative_overhead(16 << 20);   // 16MB

    REQUIRE(small > medium);
    REQUIRE(medium > large);
    REQUIRE(small > 0.9);   // fixed overhead dominates a tiny message
    REQUIRE(large < 0.05);  // bandwidth dominates a large one
}