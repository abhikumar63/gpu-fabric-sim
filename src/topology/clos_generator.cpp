#include "clos_generator.hpp"

#include <cassert>

namespace fabric {

NodeId ClosTopology::add_node(NodeType type, uint32_t pod) {
    NodeId id = static_cast<NodeId>(nodes_.size());
    nodes_.push_back(Node{id, type, pod});
    adjacency_[id] = {};
    return id;
}

LinkId ClosTopology::add_link(NodeId src, NodeId dst, double bw, double prop_delay,
                               uint32_t qcap) {
    LinkId id = static_cast<LinkId>(links_.size());
    links_.push_back(Link{id, src, dst, bw, prop_delay, qcap, 0.0, {}, 0});
    adjacency_[src].push_back(id);
    return id;
}

const std::vector<LinkId>& ClosTopology::outgoing(NodeId node) const {
    return adjacency_.at(node);
}

ClosTopology::ClosTopology(const ClosParams& params) : params_(params) {
    const uint32_t k = params.k;
    assert(k % 2 == 0 && k >= 2 && "fat-tree radix k must be even and >= 2");
    const uint32_t half = k / 2;

    // Core switches: (k/2)^2 total, organized conceptually into k/2 groups
    // so that each aggregation switch's j-th uplink lands on core group j.
    std::vector<std::vector<NodeId>> core_groups(half);
    for (uint32_t g = 0; g < half; ++g) {
        for (uint32_t c = 0; c < half; ++c) {
            core_groups[g].push_back(add_node(NodeType::Core, /*pod=*/UINT32_MAX));
        }
    }

    for (uint32_t pod = 0; pod < k; ++pod) {
        std::vector<NodeId> edge_switches, agg_switches;
        for (uint32_t e = 0; e < half; ++e) edge_switches.push_back(add_node(NodeType::Edge, pod));
        for (uint32_t a = 0; a < half; ++a)
            agg_switches.push_back(add_node(NodeType::Aggregation, pod));

        // Edge <-> Aggregation: full mesh within the pod, both directions.
        for (uint32_t e = 0; e < half; ++e) {
            for (uint32_t a = 0; a < half; ++a) {
                add_link(edge_switches[e], agg_switches[a], params.fabric_bw_bps,
                          params.prop_delay_sec, params.queue_capacity);
                add_link(agg_switches[a], edge_switches[e], params.fabric_bw_bps,
                          params.prop_delay_sec, params.queue_capacity);
            }
        }

        // Aggregation <-> Core: agg switch a's j-th uplink connects to
        // core_groups[a][j] — the standard fat-tree wiring that guarantees
        // every core switch is reachable from every pod.
        for (uint32_t a = 0; a < half; ++a) {
            for (uint32_t j = 0; j < half; ++j) {
                NodeId core = core_groups[a][j];
                add_link(agg_switches[a], core, params.fabric_bw_bps, params.prop_delay_sec,
                          params.queue_capacity);
                add_link(core, agg_switches[a], params.fabric_bw_bps, params.prop_delay_sec,
                          params.queue_capacity);
            }
        }

        // Hosts <-> Edge: half hosts per edge switch.
        for (uint32_t e = 0; e < half; ++e) {
            for (uint32_t h = 0; h < half; ++h) {
                NodeId host = add_node(NodeType::Host, pod);
                host_ids_.push_back(host);
                add_link(host, edge_switches[e], params.host_bw_bps, params.prop_delay_sec,
                          params.queue_capacity);
                add_link(edge_switches[e], host, params.host_bw_bps, params.prop_delay_sec,
                          params.queue_capacity);
            }
        }
    }
}

}  // namespace fabric