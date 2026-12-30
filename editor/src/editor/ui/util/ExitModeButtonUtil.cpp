#include "ExitModeButtonUtil.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::editor::ui::util
{
    ecs::Id CreateExitModeButton(const ecs::Id& scene, const ecs::Id& titleArea, const std::string& title)
    {
        auto* world = Application::Get()->GetWorld();
        const float left = title.empty() ? 4.f : 12.f + 11.f * static_cast<float>(title.size());

        const ecs::Id buttonEntity = world->CreateEntity(scene, "Editor Exit Mode Button");
        auto* buttonRect = world->AddComponent<se::ui::components::RectTransformComponent>(buttonEntity);
        buttonRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 0.f };
        buttonRect->minX = left;
        buttonRect->maxX = left + 50.f;
        buttonRect->minY = 5;
        buttonRect->maxY = 25;
        world->AddComponent<se::ui::components::WidgetComponent>(buttonEntity);
        auto* button = world->AddComponent<se::ui::components::ButtonComponent>(buttonEntity);
        button->image = "/engine_assets/textures/editor_button.sass";
        button->pressedImage = "/engine_assets/textures/editor_button_pressed.sass";
        button->hoveredImage = "/engine_assets/textures/editor_button_hovered.sass";
        button->onReleased.Subscribe([](input::MouseButton mouseButton, bool)
        {
            if (mouseButton == input::MouseButton::Left)
            {
                Application::Get()->GetEditor()->GetModeManager().RequestExit();
            }
        });
        world->AddChild(titleArea, buttonEntity);

        const ecs::Id textEntity = world->CreateEntity(scene, "Editor Exit Mode Text");
        auto* text = world->AddComponent<se::ui::components::TextComponent>(textEntity);
        text->font = "/engine_assets/fonts/CascadiaCode.sass";
        text->fontSize = 14;
        text->text = "Exit";
        auto* textRect = world->AddComponent<se::ui::components::RectTransformComponent>(textEntity);
        textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        textRect->minX = 9;
        textRect->minY = 3;
        world->AddComponent<se::ui::components::WidgetComponent>(textEntity);
        world->AddChild(buttonEntity, textEntity);

        return buttonEntity;
    }
}
