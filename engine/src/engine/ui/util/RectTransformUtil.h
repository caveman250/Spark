#pragma once

#include "engine/ecs/World.h"
#include "engine/ui/components/RectTransformComponent.h"

namespace se::ui::util
{
    using namespace se::ui::components;
    Rect CalculateScreenSpaceRect(const RectTransformComponent& transform, const RectTransformComponent& parentTransform);
    Rect CalculateScreenSpaceRect(const RectTransformComponent& transform, const Rect& parentRect);
    bool CompareRectTransforms(const RectTransformComponent& lhs, const RectTransformComponent& rhs);

    struct ChildDesiredSizeInfo
    {
        RectTransformComponent* rectTransform = nullptr;
        math::IntVec2 desiredSize = {};
    };
    std::unordered_map<ecs::Id, ChildDesiredSizeInfo> GetChildrenDesiredSizes(const ecs::Id& entity,
                                                                              ecs::System* system,
                                                                              const RectTransformComponent& transform);

    void TranslateChildren(const ecs::Id& entity, ecs::System* system, const math::IntVec2& delta);

    void InvalidateParent(const ecs::Id& entity,
 const ecs::System* system);
}
