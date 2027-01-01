#include "RectPlacementUtil.h"

#include "engine/Application.h"
#include "engine/ui/components/GridBoxComponent.h"
#include "engine/ui/components/HorizontalBoxComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/ScrollViewComponent.h"
#include "engine/ui/components/SplitViewComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/util/RectTransformUtil.h"

namespace se::editor::util
{
    float OffsetSign(const float anchor)
    {
        return anchor > 0.5f ? -1.f : 1.f;
    }

    float RebaseOffset(const float offset, const float oldAnchor, const float newAnchor, const float parentSize)
    {
        return OffsetSign(newAnchor) * (OffsetSign(oldAnchor) * offset + (oldAnchor - newAnchor) * parentSize);
    }

    RectPlacement GetRectPlacement(const ecs::Id& entity)
    {
        const auto* transform = Application::Get()->GetWorld()->GetComponent<se::ui::components::RectTransformComponent>(entity);
        return { transform->anchors, transform->minX, transform->minY, transform->maxX, transform->maxY };
    }

    void ApplyRectPlacement(const ecs::Id& entity, const RectPlacement& placement)
    {
        auto* world = Application::Get()->GetWorld();
        if (!world->IsAlive(entity))
        {
            return;
        }

        auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(entity);
        if (!transform)
        {
            return;
        }

        transform->anchors = placement.anchors;
        transform->minX = placement.minX;
        transform->minY = placement.minY;
        transform->maxX = placement.maxX;
        transform->maxY = placement.maxY;
        transform->needsLayout = true;
        se::ui::util::InvalidateParent(entity, nullptr);
    }

    se::ui::Rect GetParentRect(const ecs::Id& entity)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();

        const ecs::Id parent = world->GetParent(entity);
        if (parent != ecs::InvalidEntity && world->HasComponent<se::ui::components::RectTransformComponent>(parent))
        {
            return world->GetComponent<se::ui::components::RectTransformComponent>(parent)->rect;
        }

        return { math::IntVec2(0, 0), app->GetGameViewportSize() };
    }

    bool AreAnchorsEditable(const ecs::Id& entity)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id parent = world->GetParent(entity);
        return parent == ecs::InvalidEntity ||
               !(world->HasComponent<se::ui::components::HorizontalBoxComponent>(parent) ||
                 world->HasComponent<se::ui::components::VerticalBoxComponent>(parent) ||
                 world->HasComponent<se::ui::components::GridBoxComponent>(parent) ||
                 world->HasComponent<se::ui::components::ScrollViewComponent>(parent) ||
                 world->HasComponent<se::ui::components::SplitViewComponent>(parent));
    }
}
