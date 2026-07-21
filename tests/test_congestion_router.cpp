#include <catch2/catch_test_macros.hpp>

#include "../src/routing/congestion_router.hpp"

using namespace fabric;

TEST_CASE("congestion router avoids a candidate link with a nonempty queue", "[congestion_router]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    CongestionRouter router;

    // Two hosts in different pods have multiple equal-cost first hops
    // (edge switch has links to multiple agg switches within its pod).
    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[topo.hosts().size() - 1];

    // Find the edge switch src connects to, then its candidate next hops.
    LinkId host_link = topo.outgoing(src)[0];
    NodeId edge = topo.link(host_link).dst;

    auto dist = bfs_distances_from(topo, dst);
    std::vector<LinkId> candidates;
    for (LinkId lid : topo.outgoing(edge)) {
        if (dist[topo.link(lid).dst] == dist[edge] - 1) candidates.push_back(lid);
    }
    REQUIRE(candidates.size() >= 2);  // k=4 gives 2 agg switches per pod

    // Artificially load every candidate except the last one.
    for (size_t i = 0; i + 1 < candidates.size(); ++i) {
        topo.link(candidates[i]).queue.push_back(/*flow_id=*/999);
    }

    auto chosen = router.next_hop(topo, edge, dst, /*flow_id=*/42, /*now=*/0.0);
    REQUIRE(chosen.has_value());
    REQUIRE(*chosen == candidates.back());
}

TEST_CASE("congestion router picks an idle link over a busy one even with equal queue length",
          "[congestion_router]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    CongestionRouter router;

    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[topo.hosts().size() - 1];
    LinkId host_link = topo.outgoing(src)[0];
    NodeId edge = topo.link(host_link).dst;

    auto dist = bfs_distances_from(topo, dst);
    std::vector<LinkId> candidates;
    for (LinkId lid : topo.outgoing(edge)) {
        if (dist[topo.link(lid).dst] == dist[edge] - 1) candidates.push_back(lid);
    }
    REQUIRE(candidates.size() >= 2);

    // Empty queues on both, but mark the first candidate as currently busy.
    topo.link(candidates[0]).busy_until = 10.0;

    auto chosen = router.next_hop(topo, edge, dst, /*flow_id=*/1, /*now=*/1.0);
    REQUIRE(chosen.has_value());
    REQUIRE(*chosen != candidates[0]);
}

TEST_CASE("congestion router falls back to ECMP-style hashing when all candidates are equally loaded",
          "[congestion_router]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    CongestionRouter router;

    NodeId src = topo.hosts()[0];
    NodeId dst = topo.hosts()[topo.hosts().size() - 1];

    // With no load anywhere, this should behave like a valid shortest-path
    // walk to dst, same as ECMP would produce (though not necessarily the
    // identical path, since tie-breaking differs from EcmpRouter's).
    NodeId cur = src;
    int guard = 0;
    while (cur != dst && guard++ < 20) {
        auto lid = router.next_hop(topo, cur, dst, 5, 0.0);
        REQUIRE(lid.has_value());
        cur = topo.link(*lid).dst;
    }
    REQUIRE(cur == dst);
}
