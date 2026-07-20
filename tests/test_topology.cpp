#include <catch2/catch_test_macros.hpp>

#include "../src/topology/clos_generator.hpp"

using namespace fabric;

TEST_CASE("k=4 fat-tree has correct node counts", "[topology]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);

    const uint32_t half = params.k / 2;
    const uint32_t expected_core = half * half;              // 4
    const uint32_t expected_edge_agg_per_pod = half + half;   // 4 per pod
    const uint32_t expected_hosts = params.k * half * half;   // k^3/4 = 16

    uint32_t core = 0, edge = 0, agg = 0, host = 0;
    for (const auto& n : topo.nodes()) {
        switch (n.type) {
            case NodeType::Core: core++; break;
            case NodeType::Edge: edge++; break;
            case NodeType::Aggregation: agg++; break;
            case NodeType::Host: host++; break;
        }
    }

    REQUIRE(core == expected_core);
    REQUIRE(edge == params.k * half);
    REQUIRE(agg == params.k * half);
    REQUIRE(host == expected_hosts);
    REQUIRE(topo.hosts().size() == expected_hosts);
    (void)expected_edge_agg_per_pod;
}

TEST_CASE("every host has exactly one outgoing link to its edge switch", "[topology]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);

    for (NodeId h : topo.hosts()) {
        REQUIRE(topo.outgoing(h).size() == 1);
        LinkId lid = topo.outgoing(h)[0];
        REQUIRE(topo.node(topo.link(lid).dst).type == NodeType::Edge);
    }
}

TEST_CASE("fat-tree is symmetric: link count matches expected formula", "[topology]") {
    ClosParams params;
    params.k = 4;
    ClosTopology topo(params);
    const uint32_t half = params.k / 2;

    // Directed links = 2 * (edge-agg mesh per pod + agg-core per pod + host-edge per pod) * k pods
    uint32_t per_pod_undirected = (half * half) + (half * half) + (half * half);
    uint32_t expected_directed = 2 * per_pod_undirected * params.k;

    REQUIRE(topo.links().size() == expected_directed);
}
