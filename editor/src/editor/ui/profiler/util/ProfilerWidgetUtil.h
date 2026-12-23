#pragma once

#include <memory>
#include <string>

#include "ColorUtil.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/ui/Visibility.h"

namespace se::ecs
{
    class World;
}

namespace se::render
{
    class MaterialInstance;
}

namespace se::editor::ui::profiler::util
{
    std::shared_ptr<render::MaterialInstance> CreateBarMaterial(Color color);
    void SetText(ecs::World* world, const ecs::Id& entity, const std::string& value);
    void SetWidgetVisibility(ecs::World* world, const ecs::Id& entity, se::ui::Visibility visibility);
    void SetImageColor(ecs::World* world, const ecs::Id& entity, Color color);
}
