#pragma once
#include <unordered_map>
#include <vector>

#include "link.hpp"
#include "node.hpp"

namespace fabric {

// Standard k-ary fat-tree (Al-Fares/Clos), k must be even.
//   - k pods
//   - k/2 edge switches per pod, k/2 aggregation switches per pod
//   - each edge switch connects to k/2 hosts and k/2 agg switches in its pod
//   - each agg switch connects to k/2 edge switches in its pod and k/2 core switches
//   - (k/2)^2 core switches total
// Total hosts = k^3 / 4.
struct ClosParams {
    uint32_t k = 4;                    // fat-tree radix, must be even, >= 2
    double host_bw_bps = 100e9;        // 100 Gbps host-to-edge links
    double fabric_bw_bps = 400e9;      // 400 Gbps edge-agg / agg-core links
    double prop_delay_sec = 500e-9;    // 500ns per hop, typical intra-DC
    uint32_t queue_capacity = 64;      // flows queued before a link starts dropping
};

class ClosTopology {
public:
    explicit ClosTopology(const ClosParams& params);

    const std::vector<Node>& nodes() const { return nodes_; }
    std::vector<Link>& links() { return links_; }
    const std::vector<Link>& links() const { return links_; }

    // Adjacency: node -> list of outgoing link ids from that node.
    const std::vector<LinkId>& outgoing(NodeId node) const;

    const std::vector<NodeId>& hosts() const { return host_ids_; }

    Link& link(LinkId id) { return links_[id]; }
    const Link& link(LinkId id) const { return links_[id]; }
    const Node& node(NodeId id) const { return nodes_[id]; }

private:
    LinkId add_link(NodeId src, NodeId dst, double bw, double prop_delay, uint32_t qcap);
    NodeId add_node(NodeType type, uint32_t pod);

    ClosParams params_;
    std::vector<Node> nodes_;
    std::vector<Link> links_;
    std::vector<NodeId> host_ids_;
    std::unordered_map<NodeId, std::vector<LinkId>> adjacency_;
};

}  // namespace fabric
