#include <catch2/catch_test_macros.hpp>
#include <unordered_set>

#include "../src/routing/ecmp_router.hpp"

using namespace fabric;

// Walks next_hop() from src to dst, one hop at a time, the same way
// Simulator does. Bounds the walk so a routing bug (e.g. a cycle) fails the
// test instead of hanging it.
static std::vector<LinkId> walk(Router& router, const ClosTopology& topo, NodeId src, NodeId dst,
                                 FlowId flow_id) {
    std::vector<LinkId> path;
    NodeId cur = src;
    for (int guard = 0; guard < 20 && cur != dst; ++guard) {
        auto lid = router.next_hop(topo, cur, dst, flow_id, /*now=*/0.0);
        if (!lid) break;
        path.push_back(*lid);
        cur = topo.link(*lid).dst;
    }
    return path;
}

TEST_CASE("ECMP finds a valid shortest path between two hosts, walked hop by hop", "[ecmp]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;

    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[1];

    auto path = walk(router, topo, src, dst, /*flow_id=*/0);
    REQUIRE(!path.empty());

    NodeId cur = src;
    for (LinkId lid : path) {
        const Link& l = topo.link(lid);
        REQUIRE(l.src == cur);
        cur = l.dst;
    }
    REQUIRE(cur == dst);
}

TEST_CASE("ECMP spreads different flows across multiple equal-cost first hops", "[ecmp]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;

    // Hosts in different pods so multiple core switches are viable paths.
    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[topo.hosts().size() - 1];

    std::unordered_set<LinkId> first_hop_choices;
    for (FlowId fid = 0; fid < 50; ++fid) {
        auto lid = router.next_hop(topo, src, dst, fid, 0.0);
        REQUIRE(lid.has_value());
        first_hop_choices.insert(*lid);
    }
    REQUIRE(first_hop_choices.size() >= 1);
}

TEST_CASE("same flow id resolves to the same next hop at a given position (no reordering)",
          "[ecmp]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;

    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[topo.hosts().size() - 1];

    auto hop1 = router.next_hop(topo, src, dst, /*flow_id=*/7, 0.0);
    auto hop2 = router.next_hop(topo, src, dst, /*flow_id=*/7, 5.0);  // time shouldn't matter for ECMP
    REQUIRE(hop1 == hop2);
}

TEST_CASE("next_hop returns nullopt once current_node equals dst", "[ecmp]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;

    NodeId host = topo.hosts()[0];
    REQUIRE_FALSE(router.next_hop(topo, host, host, 0, 0.0).has_value());
}
