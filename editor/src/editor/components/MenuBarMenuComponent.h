#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/ecs/Signal.h"

namespace se::editor::components
{
    struct MenuBarMenuComponent : ecs::Component
    {
        SPARK_COMPONENT(EditorOnly)

        ecs::Id menuBar = ecs::InvalidEntity;
        std::vector<std::pair<std::string, std::function<void()>>> options = {};
        ecs::Id dropDown = ecs::InvalidEntity;
        std::shared_ptr<bool> isOpen = std::make_shared<bool>(false);
        bool openedByHover = false;

        ecs::Signal<> onSwitchRequested = {};
    };
}
