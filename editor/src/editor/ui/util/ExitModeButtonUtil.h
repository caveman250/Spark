#pragma once

#include "spark.h"
#include "engine/ecs/ecs_fwd.h"

namespace se::editor::ui::util
{
    ecs::Id CreateExitModeButton(const ecs::Id& scene, const ecs::Id& titleArea, const std::string& title);
}
