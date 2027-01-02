#pragma once

#include "editor/ui/Style.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/ui/Anchors.h"

#include <functional>
#include <string>

namespace se::editor::ui::util
{
    enum class ButtonStyle
    {
        Panel,
        TitleBar,
        Icon
    };

    struct ButtonParams
    {
        ecs::Id parent;
        std::string name = {};
        ButtonStyle style = ButtonStyle::Panel;
        se::ui::Anchors anchors = {};
        float minX = 0.f;
        float maxX = 0.f;
        float minY = 0.f;
        float maxY = 0.f;
        std::function<void()> onClick = {};
    };

    ecs::Id CreateButton(const ButtonParams& params);
    void AddButtonLabel(const ecs::Id& button, const std::string& label, float offsetY, const math::Vec3& colour = style::TextColour);
    ecs::Id AddButtonIcon(const ecs::Id& button, float size);
    void SetButtonIcon(const ecs::Id& icon, const std::string& texture);
    void AddIconButton(const ecs::Id& entity, const char* texture, std::function<void()> onClick);
}
