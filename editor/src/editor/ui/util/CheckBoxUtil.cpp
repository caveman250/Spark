#include "CheckBoxUtil.h"

#include "editor/Editor.h"
#include "editor/ui/util/ButtonUtil.h"
#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::editor::ui::util
{
    static constexpr float TickSize = 12.f;

    CheckBox CreateCheckBox(const ecs::Id& parent, const bool checked, std::function<void()> onToggle)
    {
        auto* world = Application::Get()->GetWorld();

        CheckBox checkBox = {};
        checkBox.entity = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), "Check Box");
        world->AddComponent<se::ui::components::RectTransformComponent>(checkBox.entity)->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddComponent<se::ui::components::WidgetComponent>(checkBox.entity);
        world->AddComponent<se::ui::components::ImageComponent>(checkBox.entity);
        auto* button = world->AddComponent<se::ui::components::ButtonComponent>(checkBox.entity);
        button->onReleased.Subscribe([onToggle = std::move(onToggle)](input::MouseButton, bool)
        {
            onToggle();
        });
        world->AddChild(parent, checkBox.entity);

        checkBox.tick = AddButtonIcon(checkBox.entity, TickSize);
        SetButtonIcon(checkBox.tick, "/engine_assets/textures/editor_check.sass");
        SetCheckBoxChecked(checkBox, checked);
        return checkBox;
    }

    void SetCheckBoxChecked(const CheckBox& checkBox, const bool checked)
    {
        auto* world = Application::Get()->GetWorld();
        if (auto* button = world->GetComponent<se::ui::components::ButtonComponent>(checkBox.entity))
        {
            button->material = std::make_shared<render::MaterialInstance>(checked ?
                "/engine_assets/materials/editor_checkbox_checked.sass" : "/engine_assets/materials/editor_checkbox.sass");
            button->hoveredMaterial = std::make_shared<render::MaterialInstance>(checked ?
                "/engine_assets/materials/editor_checkbox_checked_hovered.sass" : "/engine_assets/materials/editor_checkbox_hovered.sass");
        }

        if (auto* widget = world->GetComponent<se::ui::components::WidgetComponent>(checkBox.tick))
        {
            widget->visibility = checked ? se::ui::Visibility::Visible : se::ui::Visibility::Hidden;
            widget->dirty = true;
        }
    }
}
