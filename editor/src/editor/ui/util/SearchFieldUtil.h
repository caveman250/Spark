#pragma once

#include "engine/ecs/ecs_fwd.h"

#include <string>

namespace se::editor::ui::util
{
    struct SearchField
    {
        ecs::Id background = {};
        ecs::Id placeholder = {};
        ecs::Id text = {};
        std::string hint = {};
        bool active = false;
    };

    SearchField CreateSearchField(const ecs::Id& parent, const std::string& hint);
    std::string UpdateSearchField(SearchField& field);
    void ClearSearchField(const SearchField& field);
}
