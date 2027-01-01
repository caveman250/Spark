#include "ReparentUtil.h"

#include <algorithm>
#include <limits>

#include "OutlineLayoutUtil.h"
#include "engine/Application.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/util/TransformUtil.h"
#include "engine/ui/components/RectTransformComponent.h"

namespace se::editor::ui::util
{
    void CollectParentChanges(ecs::World* world, const OutlineItem& item, const uint64_t scope, std::vector<std::pair<ecs::Id, ecs::Id>>& changes)
    {
        for (const auto& child : item.children)
        {
            if (IsOutlineFolder(child.id))
            {
                CollectParentChanges(world, child, scope, changes);
                continue;
            }

            if (world->GetParent(child.id).id != scope)
            {
                changes.emplace_back(child.id, scope);
            }
            CollectParentChanges(world, child, child.id, changes);
        }
    }

    void CollectTopEntities(const OutlineItem& item, std::vector<uint64_t>& entities)
    {
        if (!IsOutlineFolder(item.id))
        {
            entities.push_back(item.id);
            return;
        }

        for (const auto& child : item.children)
        {
            CollectTopEntities(child, entities);
        }
    }

    uint64_t FindParentEntity(OutlineItem& root, uint64_t container)
    {
        while (IsOutlineFolder(container))
        {
            container = FindOutlineContainer(root, container)->id;
        }
        return container;
    }

    static math::Mat4 BuildHierarchyTransform(ecs::World* world, const ecs::Id& entity)
    {
        if (entity == ecs::InvalidEntity)
        {
            return math::Mat4(1.f);
        }

        const auto parent = BuildHierarchyTransform(world, world->GetParent(entity));
        const auto* transform = world->GetComponent<ecs::components::TransformComponent>(entity);
        return transform ? parent * ecs::util::BuildLocalTransform(*transform) : parent;
    }

    std::optional<std::pair<LocalTransform, LocalTransform>> BuildReparentedTransforms(ecs::World* world, const ecs::Id& entity, const ecs::Id& newParent)
    {
        const auto* transform = world->GetComponent<ecs::components::TransformComponent>(entity);
        if (!transform)
        {
            return std::nullopt;
        }

        const LocalTransform before = { transform->pos, transform->rot, transform->scale };
        const math::Mat4 parentWorld = BuildHierarchyTransform(world, newParent);
        math::Vec3 position;
        math::Vec3 scale;
        math::Quat rotation;
        math::DecomposeTransform(parentWorld, position, rotation, scale);
        if (scale.x == 0.f || scale.y == 0.f || scale.z == 0.f)
        {
            return std::make_pair(before, before);
        }

        const math::Mat4 local = math::Inverse(parentWorld) * BuildHierarchyTransform(world, entity);
        math::DecomposeTransform(local, position, rotation, scale);
        const math::Vec3 inverseScale = {
            scale.x != 0.f ? 1.f / scale.x : 0.f,
            scale.y != 0.f ? 1.f / scale.y : 0.f,
            scale.z != 0.f ? 1.f / scale.z : 0.f
        };
        const math::Vec3 euler = math::EulerFromMat4(local * math::Scale(inverseScale));
        return std::make_pair(before, LocalTransform{ position, euler, scale });
    }

    static void SetParent(ecs::World* world, const ecs::Id& entity, const ecs::Id& parent, const size_t childIndex, const LocalTransform* local)
    {
        if (const ecs::Id oldParent = world->GetParent(entity); oldParent != ecs::InvalidEntity)
        {
            world->RemoveChild(oldParent, entity);
            world->ProcessAllPending();
        }

        if (parent != ecs::InvalidEntity)
        {
            world->InsertChild(parent, entity, std::min(childIndex, world->GetChildren(parent).size()));
        }
        else if (!world->HasComponent<ecs::components::RootComponent>(entity))
        {
            world->AddComponent<ecs::components::RootComponent>(entity);
        }
        world->ProcessAllPending();

        if (auto* transform = world->GetComponent<ecs::components::TransformComponent>(entity))
        {
            if (local)
            {
                transform->pos = local->pos;
                transform->rot = local->rot;
                transform->scale = local->scale;
            }
            transform->parent = nullptr;
        }
        world->RefreshTransformParents();

        for (const ecs::Id& changed : { entity, parent })
        {
            if (changed == ecs::InvalidEntity)
            {
                continue;
            }

            if (auto* rect = world->GetComponent<se::ui::components::RectTransformComponent>(changed))
            {
                rect->needsLayout = true;
            }
        }
    }

    void ApplyReparents(const std::vector<Reparent>& reparents, const TransactionEntities& entities, const bool undo)
    {
        auto* world = Application::Get()->GetWorld();
        for (const auto& reparent : reparents)
        {
            const ecs::Id entity = entities[reparent.entity];
            const auto& parentIndex = undo ? reparent.oldParent : reparent.newParent;
            const ecs::Id parent = parentIndex ? entities[*parentIndex] : ecs::Id(ecs::InvalidEntity);
            if (!world->IsAlive(entity) || (parentIndex && !world->IsAlive(parent)))
            {
                continue;
            }

            const LocalTransform* local = nullptr;
            if (reparent.transforms)
            {
                local = undo ? &reparent.transforms->first : &reparent.transforms->second;
            }
            SetParent(world, entity, parent, undo ? reparent.childIndex : std::numeric_limits<size_t>::max(), local);
        }
    }
}
