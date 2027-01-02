#pragma once

#include "engine/ecs/ecs_fwd.h"

namespace se::editor::ui::util
{
    void StyleFloatingWindow(const ecs::Id& window, const ecs::Id& titleArea, const ecs::Id& contentArea);
}
