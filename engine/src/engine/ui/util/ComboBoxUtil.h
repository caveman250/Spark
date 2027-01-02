#pragma once

#include "engine/ecs/World.h"

namespace se::ui::components
{
    struct ComboBoxComponent;
    struct RectTransformComponent;
}

namespace se::ecs
{
    class System;
}

namespace se::ui::util
{
    struct NewComboBox
    {
        ecs::Id id;
        ecs::Id collapsedText;
        components::ComboBoxComponent* comboBox;
        components::RectTransformComponent* rectTransform;
    };

    struct ComboBoxParams
    {
        int fontSize = 14;
        std::vector<std::string> options = {};
        std::function<void(int)> onItemSelected = nullptr;
        int selectedIndex = 0;
        ecs::Id scene = false;
        float minHeight = 0.f;
    };

    NewComboBox CreateComboBox(ComboBoxParams& params);
}
