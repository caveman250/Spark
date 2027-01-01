#pragma once

#include "engine/ecs/ecs_fwd.h"
#include "engine/ui/Anchors.h"
#include "engine/ui/Rect.h"

namespace se::editor::util
{
    struct RectPlacement
    {
        se::ui::Anchors anchors = {};
        float minX = 0.f;
        float minY = 0.f;
        float maxX = 0.f;
        float maxY = 0.f;

        bool operator==(const RectPlacement& rhs) const
        {
            return anchors.left == rhs.anchors.left && anchors.right == rhs.anchors.right &&
                   anchors.top == rhs.anchors.top && anchors.bottom == rhs.anchors.bottom &&
                   minX == rhs.minX && minY == rhs.minY && maxX == rhs.maxX && maxY == rhs.maxY;
        }
    };

    float OffsetSign(float anchor);
    float RebaseOffset(float offset, float oldAnchor, float newAnchor, float parentSize);
    RectPlacement GetRectPlacement(const ecs::Id& entity);
    void ApplyRectPlacement(const ecs::Id& entity, const RectPlacement& placement);
    se::ui::Rect GetParentRect(const ecs::Id& entity);
    bool AreAnchorsEditable(const ecs::Id& entity);
}
