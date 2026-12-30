#pragma once

#include "engine/ecs/ecs_fwd.h"
#include "engine/ui/components/RectTransformComponent.h"

#include <functional>
#include <string>

namespace se::editor::ui::util
{
    inline constexpr int PanelFontSize = 14;
    inline constexpr const char* PanelFontPath = "/engine_assets/fonts/CascadiaCode.sass";

    struct Section
    {
        ecs::Id header;
        ecs::Id list;
    };

    ecs::Id CreateWidget(const ecs::Id& scene, const ecs::Id& parent, const se::ui::Anchors& anchors);
    se::ui::components::RectTransformComponent& GetRect(const ecs::Id& entity);
    void SetImage(const ecs::Id& entity, const char* material);
    ecs::Id CreateBox(const ecs::Id& scene, const ecs::Id& parent, float spacing);
    ecs::Id AddText(const ecs::Id& scene, const ecs::Id& parent, const std::string& label, const se::ui::Anchors& anchors,
                    int fontSize = PanelFontSize);
    ecs::Id AddEditableText(const ecs::Id& scene, const ecs::Id& parent, std::function<void(const std::string&)> onCommitted);
    void AddIconButton(const ecs::Id& entity, const char* texture, std::function<void()> onClick);
    Section CreateSection(const ecs::Id& scene, const ecs::Id& parent, const std::string& title, std::function<void()> onAdd);
    void Invalidate(const Section& section);
}
