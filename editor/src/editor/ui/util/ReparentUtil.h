#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "editor/Transactions.h"
#include "editor/ui/OutlineLayout.h"
#include "engine/math/math.h"

namespace se::ecs
{
    class World;
}

namespace se::editor::ui::util
{
    struct LocalTransform
    {
        math::Vec3 pos = {};
        math::Vec3 rot = {};
        math::Vec3 scale = {};
    };

    struct Reparent
    {
        size_t entity = 0;
        std::optional<size_t> oldParent;
        std::optional<size_t> newParent;
        size_t childIndex = 0;
        std::optional<std::pair<LocalTransform, LocalTransform>> transforms;
    };

    void CollectParentChanges(ecs::World* world, const OutlineItem& item, const uint64_t scope, std::vector<std::pair<ecs::Id, ecs::Id>>& changes);
    void CollectTopEntities(const OutlineItem& item, std::vector<uint64_t>& entities);
    uint64_t FindParentEntity(OutlineItem& root, uint64_t container);
    std::optional<std::pair<LocalTransform, LocalTransform>> BuildReparentedTransforms(ecs::World* world, const ecs::Id& entity, const ecs::Id& newParent);
    void ApplyReparents(const std::vector<Reparent>& reparents, const TransactionEntities& entities, const bool undo);
}
