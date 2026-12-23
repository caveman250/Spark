#pragma once

#include <string_view>

#include "engine/ecs/ecs_fwd.h"
#include "engine/math/math.h"

namespace se::ui::util
{
    struct Tooltip
    {
        ecs::Id parent = ecs::InvalidEntity;
        ecs::Id entity = ecs::InvalidEntity;
        ecs::Id text = ecs::InvalidEntity;
    };

    // Creates a hidden tooltip. It is kept inside the parent's rect, so the parent is usually full screen.
    Tooltip CreateTooltip(const ecs::Id& scene, const ecs::Id& parent);
    // Shows the text, which may have several lines, next to the mouse.
    void ShowTooltip(const Tooltip& tooltip, std::string_view text, const math::IntVec2& mousePosition);
    void HideTooltip(const Tooltip& tooltip);
}
