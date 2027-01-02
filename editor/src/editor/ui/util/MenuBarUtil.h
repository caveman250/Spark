#pragma once

#include "spark.h"

namespace se::editor::ui::util
{
    using MenuOptions = std::vector<std::pair<std::string, std::function<void()>>>;

    struct MenuBar
    {
        ecs::Id entity = ecs::InvalidEntity;
        ecs::Id scene = ecs::InvalidEntity;
        float height = 0.f;
        float nextMenuX = 0.f;
    };

    MenuBar CreateMenuBar(const ecs::Id& scene, float top);

    void AddMenu(MenuBar& menuBar, const std::string& title, const MenuOptions& options);

    void AddFileMenu(MenuBar& menuBar, const MenuOptions& options, const MenuOptions& appOptions);
}
