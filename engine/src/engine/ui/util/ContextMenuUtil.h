#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/ecs/System.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/Rect.h"

namespace se::ui::util
{
    constexpr int ContextMenuLayer = -1000;

    struct ContextMenuParams
    {
        int fontSize = 14;
        int minWidth = 200;
        float verticalPadding = 0.f;
        std::string background = "/engine_assets/materials/editor_context_menu.sass";
        std::string highlight = "/engine_assets/materials/editor_tree_hovered.sass";
        math::IntVec2 mousePos = {};
        ecs::Id scene = ecs::InvalidEntity;
        std::vector<std::pair<std::string, std::function<void()>>> options = {};
        ecs::System* system = nullptr;
        std::optional<Rect> ownerRect = {};
        std::shared_ptr<bool> isOpen = {};

        void AddOption(const std::string& name, const std::function<void()>& cb);
    };

    ecs::Id CreateContextMenu(ContextMenuParams& params);
}