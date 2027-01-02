#include "FloatingWindowUtil.h"

#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"

namespace se::editor::ui::util
{
    static constexpr float WindowBorder = 1.f;

    void StyleFloatingWindow(const ecs::Id& window, const ecs::Id& titleArea, const ecs::Id& contentArea)
    {
        auto* world = Application::Get()->GetWorld();
        world->GetComponent<se::ui::components::ImageComponent>(window)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_floating_window.sass");

        auto* titleImage = world->GetComponent<se::ui::components::ImageComponent>(titleArea);
        if (!titleImage)
        {
            titleImage = world->AddComponent<se::ui::components::ImageComponent>(titleArea);
        }
        titleImage->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_floating_window_title_bar.sass");

        auto* titleRect = world->GetComponent<se::ui::components::RectTransformComponent>(titleArea);
        titleRect->minX = titleRect->maxX = titleRect->minY = WindowBorder;

        auto* contentRect = world->GetComponent<se::ui::components::RectTransformComponent>(contentArea);
        contentRect->minX = contentRect->maxX = contentRect->maxY = WindowBorder;
    }
}
