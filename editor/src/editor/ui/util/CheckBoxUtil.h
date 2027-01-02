#pragma once

#include "engine/ecs/ecs_fwd.h"

#include <functional>

namespace se::editor::ui::util
{
    struct CheckBox
    {
        ecs::Id entity = {};
        ecs::Id tick = {};
    };

    CheckBox CreateCheckBox(const ecs::Id& parent, bool checked, std::function<void()> onToggle);
    void SetCheckBoxChecked(const CheckBox& checkBox, bool checked);
}
