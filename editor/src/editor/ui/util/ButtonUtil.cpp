#include "ButtonUtil.h"

#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::editor::ui::util
{
    ecs::Id CreateButton(const ButtonParams& params)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), params.name);
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        rect->anchors = params.anchors;
        rect->minX = params.minX;
        rect->maxX = params.maxX;
        rect->minY = params.minY;
        rect->maxY = params.maxY;
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        world->AddComponent<se::ui::components::ImageComponent>(entity);

        auto* button = world->AddComponent<se::ui::components::ButtonComponent>(entity);
        if (params.style != ButtonStyle::Icon)
        {
            const bool panel = params.style == ButtonStyle::Panel;
            button->material = std::make_shared<render::MaterialInstance>(panel ?
                "/engine_assets/materials/editor_button.sass" : "/engine_assets/materials/editor_title_bar_button.sass");
            button->hoveredMaterial = std::make_shared<render::MaterialInstance>(panel ?
                "/engine_assets/materials/editor_button_hovered.sass" : "/engine_assets/materials/editor_title_bar_button_hovered.sass");
            button->pressedMaterial = std::make_shared<render::MaterialInstance>(panel ?
                "/engine_assets/materials/editor_button_pressed.sass" : "/engine_assets/materials/editor_title_bar_button_pressed.sass");
        }
        button->onReleased.Subscribe([onClick = params.onClick](const input::MouseButton mouseButton, bool)
        {
            if (mouseButton == input::MouseButton::Left)
            {
                onClick();
            }
        });
        world->AddChild(params.parent, entity);
        return entity;
    }

    void AddButtonLabel(const ecs::Id& button, const std::string& label, const float offsetY, const math::Vec3& colour)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), label + " Label");
        auto* text = world->AddComponent<se::ui::components::TextComponent>(entity);
        text->font = style::FontPath;
        text->fontSize = style::FontSize;
        text->text = label;
        text->textColour = colour;
        text->alignment = se::ui::text::Alignment::Center;
        text->wrap = se::ui::text::WrapMode::Crop;
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->minY = offsetY;
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        world->AddChild(button, entity);
    }

    ecs::Id AddButtonIcon(const ecs::Id& button, const float size)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id icon = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), "Button Icon");
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(icon);
        rect->anchors = { .left = 0.5f, .right = 0.5f, .top = 0.5f, .bottom = 0.5f };
        rect->minX = rect->minY = -size / 2.f;
        rect->maxX = rect->maxY = size / 2.f;
        world->AddComponent<se::ui::components::WidgetComponent>(icon);
        world->AddComponent<se::ui::components::ImageComponent>(icon)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/ui_alpha_texture.sass");
        world->AddChild(button, icon);
        return icon;
    }

    void SetButtonIcon(const ecs::Id& icon, const std::string& texture)
    {
        const asset::AssetReference<asset::Texture> reference = texture;
        Application::Get()->GetWorld()->GetComponent<se::ui::components::ImageComponent>(icon)->materialInstance->SetUniform("Texture", 1, &reference);
    }

    void AddIconButton(const ecs::Id& entity, const char* texture, std::function<void()> onClick)
    {
        auto* button = Application::Get()->GetWorld()->AddComponent<se::ui::components::ButtonComponent>(entity);
        button->image = texture;
        button->hoveredImage = texture;
        button->pressedImage = texture;
        button->onReleased.Subscribe([onClick = std::move(onClick)](input::MouseButton, bool)
        {
            onClick();
        });
    }
}
