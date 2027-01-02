#pragma once

#include "spark.h"
#include "engine/asset/font/Font.h"
#include "engine/ecs/Signal.h"
#include "engine/render/MaterialInstance.h"

namespace se::ui::components
{
    struct TreeNodeComponent : ecs::Component
    {
        SPARK_WIDGET_COMPONENT()

        bool collapsed = false;
        bool selectable = true;
        bool filteredOut = false;
        ecs::Signal<bool> onCollapsedStateChange = {};
        std::string text = "";
        ecs::Signal<> onSelected = {};
        std::shared_ptr<asset::Font> font = nullptr;
        int fontSize = 16;
        int depth = 0;
        ecs::Id treeView = ecs::InvalidEntity;
        ecs::Id indicator = ecs::InvalidEntity;
        std::shared_ptr<render::MaterialInstance> selectedMaterial = {};
        std::shared_ptr<render::MaterialInstance> hoveredMaterial = {};
        std::vector<std::pair<std::string, std::function<void()>>> contextOptions = {};
    };
}