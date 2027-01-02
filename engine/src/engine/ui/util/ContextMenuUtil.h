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
        float padding = 4.f;
        std::string background = "/engine_assets/materials/editor_popup.sass";
        std::string highlight = "/engine_assets/materials/editor_popup_item_highlighted.sass";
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