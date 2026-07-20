#pragma once
#include <cstdint>
#include <string>

#include "../core/event.hpp"

namespace fabric {

enum class NodeType { Host, Edge, Aggregation, Core };

struct Node {
    NodeId id;
    NodeType type;
    uint32_t pod = 0;  // which pod this node belongs to (hosts/edge/agg); core nodes span all pods

    std::string label() const {
        switch (type) {
            case NodeType::Host: return "host" + std::to_string(id);
            case NodeType::Edge: return "edge" + std::to_string(id);
            case NodeType::Aggregation: return "agg" + std::to_string(id);
            case NodeType::Core: return "core" + std::to_string(id);
        }
        return "node" + std::to_string(id);
    }
};

}  // namespace fabric
