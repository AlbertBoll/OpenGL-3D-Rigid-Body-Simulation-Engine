#pragma once
#include "Component/RenderComponents.h"
#include "Core/UUID.h"
#include <entt/entt.hpp>
#include <vector>

// Owner-thread topology shared by world synchronization and render observation.
// Only UpdateWorldTransforms installs this graph. Its handles are valid for the
// immediately following observation, never a substitute for validating a new frame.
namespace GEngine::RenderCpu
{
    struct C3WorldNode
    {
        entt::entity handle;
        UUID uuid;
        EntityRenderId identity{}, parentIdentity{};
        std::size_t parent = SIZE_MAX;
    };
    struct C3TopologyInput
    {
        entt::entity handle;
        UUID uuid, parent{0};
        EntityRenderId identity{}, parentIdentity{};
        bool relationship{}, transform{}, anchor{};
        bool operator==(const C3TopologyInput&) const = default;
    };
    struct C3WorldGraph
    {
        std::vector<C3WorldNode> nodes;
        std::vector<std::size_t> order;
        std::vector<C3TopologyInput> observed;
    };
}
