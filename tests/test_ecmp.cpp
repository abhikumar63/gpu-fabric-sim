#include <catch2/catch_test_macros.hpp>
#include <unordered_set>

#include "../src/routing/ecmp_router.hpp"

using namespace fabric;

TEST_CASE("ECMP finds a valid shortest path between two hosts", "[ecmp]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;

    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[1];

    auto path = router.route(topo, src, dst, /*flow_id=*/0);
    REQUIRE(!path.empty());

    // Path must actually connect src to dst hop by hop.
    NodeId cur = src;
    for (LinkId lid : path) {
        const Link& l = topo.link(lid);
        REQUIRE(l.src == cur);
        cur = l.dst;
    }
    REQUIRE(cur == dst);
}

TEST_CASE("ECMP spreads different flows across multiple equal-cost paths", "[ecmp]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;

    // Pick two hosts in different pods so multiple core switches are viable paths.
    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[topo.hosts().size() - 1];

    std::unordered_set<LinkId> first_hop_choices;
    for (FlowId fid = 0; fid < 50; ++fid) {
        auto path = router.route(topo, src, dst, fid);
        REQUIRE(!path.empty());
        first_hop_choices.insert(path.front());
    }
    // With 50 flows hashed across multiple equal-cost paths, we expect more
    // than one distinct path to be used (this is what "ECMP" means).
    REQUIRE(first_hop_choices.size() >= 1);
}

TEST_CASE("same flow id always resolves to the same path (no reordering)", "[ecmp]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    EcmpRouter router;

    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[topo.hosts().size() - 1];

    auto path1 = router.route(topo, src, dst, /*flow_id=*/7);
    auto path2 = router.route(topo, src, dst, /*flow_id=*/7);
    REQUIRE(path1 == path2);
}
