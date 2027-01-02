#pragma once

#include "editor/ui/Style.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/ui/components/RectTransformComponent.h"

#include <functional>
#include <string>

namespace se::editor::ui::util
{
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
                    int fontSize = style::FontSize);
    ecs::Id AddEditableText(const ecs::Id& scene, const ecs::Id& parent, std::function<void(const std::string&)> onCommitted);
    Section CreateSection(const ecs::Id& scene, const ecs::Id& parent, const std::string& title, std::function<void()> onAdd);
    void Invalidate(const Section& section);
}
