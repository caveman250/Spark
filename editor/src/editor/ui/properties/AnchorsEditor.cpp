#include "AnchorsEditor.h"

#include "editor/Transactions.h"
#include "editor/util/RectPlacementUtil.h"
#include "engine/Application.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "platform/IWindow.h"

namespace se::editor::ui::properties
{
    DEFINE_PROPERTY_EDITOR(se::ui::Anchors, AnchorsEditor, Anchors);

    static float EdgeToAnchor(const int edge, const int parentSize)
    {
        const float anchor = std::clamp(static_cast<float>(edge) / parentSize, 0.f, 1.f);
        const bool truncatesShort = edge <= parentSize && static_cast<int>(anchor * parentSize) < edge;
        return truncatesShort ? std::nextafter(anchor, 1.f) : anchor;
    }

    static void SnapAnchorsToCorners(const ecs::Id& entity)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        if (!world->IsAlive(entity) || !se::editor::util::AreAnchorsEditable(entity))
        {
            return;
        }

        const auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(entity);
        if (!transform || transform->rect.topLeft.x == std::numeric_limits<int>::max())
        {
            return;
        }

        const se::ui::Rect parentRect = se::editor::util::GetParentRect(entity);
        if (parentRect.size.x <= 0 || parentRect.size.y <= 0)
        {
            return;
        }

        const math::IntVec2 min = transform->rect.topLeft - parentRect.topLeft;
        const math::IntVec2 max = min + transform->rect.size;
        const se::ui::Anchors anchors = {
            .left = EdgeToAnchor(min.x, parentRect.size.x),
            .right = EdgeToAnchor(max.x, parentRect.size.x),
            .top = EdgeToAnchor(min.y, parentRect.size.y),
            .bottom = EdgeToAnchor(max.y, parentRect.size.y)
        };

        const float scale = app->GetWindow()->GetContentScale();
        const auto offset = [scale](const int edge, const float anchor, const int parentSize)
        {
            const bool onAnchor = edge >= 0 && edge <= parentSize;
            return onAnchor ? 0.f : se::editor::util::RebaseOffset(edge / scale, 0.f, anchor, parentSize / scale);
        };

        const se::editor::util::RectPlacement previous = se::editor::util::GetRectPlacement(entity);
        const se::editor::util::RectPlacement snapped = {
            .anchors = anchors,
            .minX = offset(min.x, anchors.left, parentRect.size.x),
            .minY = offset(min.y, anchors.top, parentRect.size.y),
            .maxX = offset(max.x, anchors.right, parentRect.size.x),
            .maxY = offset(max.y, anchors.bottom, parentRect.size.y)
        };
        if (snapped == previous)
        {
            return;
        }

        Transactions::Get()->PushEntityAction({ entity },
        [snapped](TransactionEntities& entities)
        {
            se::editor::util::ApplyRectPlacement(entities[0], snapped);
        },
        [previous](TransactionEntities& entities)
        {
            se::editor::util::ApplyRectPlacement(entities[0], previous);
        });
    }

    static ecs::Id CreateRow(const std::string& name, const ecs::Id& parent)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();

        const ecs::Id row = world->CreateEntity(app->GetEditor()->GetEditorScene(), name);
        world->AddComponent<se::ui::components::RectTransformComponent>(row);
        world->AddComponent<se::ui::components::WidgetComponent>(row);
        world->AddChild(parent, row);
        return row;
    }

    static void AddField(NumberEditor<float>& field,
                         const std::string& name,
                         float* value,
                         const ecs::Id& row,
                         const se::ui::Anchors& anchors)
    {
        field.SetValue(value, nullptr);
        field.ConstructUI({
            .name = name,
            .type = reflect::TypeResolver<float>::Get(),
            .value = value,
            .anchors = anchors,
            .constructTitle = true,
            .valueAnchor = 0.2f
        });
        field.GetRectTransform()->minX = 2;
        field.GetRectTransform()->maxX = anchors.right > 0.5f ? 2.f : -2.f;
        Application::Get()->GetWorld()->AddChild(row, field.GetWidgetId());
    }

    static void AddSnapButton(const ecs::Id& parent, const ecs::Id& entity)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        const auto* editor = app->GetEditor();

        const ecs::Id buttonEntity = world->CreateEntity(editor->GetEditorScene(), "Anchors To Corners Button");
        world->AddComponent<se::ui::components::RectTransformComponent>(buttonEntity);
        world->AddComponent<se::ui::components::ImageComponent>(buttonEntity);
        auto* button = world->AddComponent<se::ui::components::ButtonComponent>(buttonEntity);
        button->image = "/engine_assets/textures/editor_panel_button.sass";
        button->hoveredImage = "/engine_assets/textures/editor_panel_button_hovered.sass";
        button->pressedImage = "/engine_assets/textures/editor_button_pressed.sass";
        button->onReleased.Subscribe([entity](const input::MouseButton mouseButton, bool)
        {
            if (mouseButton == input::MouseButton::Left)
            {
                SnapAnchorsToCorners(entity);
            }
        });
        world->AddChild(parent, buttonEntity);

        const ecs::Id textEntity = world->CreateEntity(editor->GetEditorScene(), "Text");
        auto* text = world->AddComponent<se::ui::components::TextComponent>(textEntity);
        text->font = "/engine_assets/fonts/CascadiaCode.sass";
        text->fontSize = 14;
        text->text = "Anchors to Corners";
        text->alignment = se::ui::text::Alignment::Center;
        auto* textRect = world->AddComponent<se::ui::components::RectTransformComponent>(textEntity);
        textRect->minY = 4;
        textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddComponent<se::ui::components::WidgetComponent>(textEntity);
        world->AddChild(buttonEntity, textEntity);
    }

    void AnchorsEditor::SetValue(void* value, const reflect::Type*)
    {
        m_Value = static_cast<se::ui::Anchors*>(value);
    }

    void AnchorsEditor::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        auto* app = Application::Get();
        auto* world = app->GetWorld();

        const ecs::Id box = CreateRow("Anchors Editor Box", m_Content);
        world->GetComponent<se::ui::components::RectTransformComponent>(box)->anchors =
            { params.constructTitle ? params.valueAnchor : 0.f, 1.f, 0.f, 1.f };
        world->AddComponent<se::ui::components::VerticalBoxComponent>(box)->spacing = 4;

        const ecs::Id horizontalRow = CreateRow("Anchors Editor Horizontal Row", box);
        AddField(m_LeftEditor, "L", &m_Value->left, horizontalRow, { 0.f, 0.5f, 0.f, 1.f });
        AddField(m_RightEditor, "R", &m_Value->right, horizontalRow, { 0.5f, 1.f, 0.f, 1.f });

        const ecs::Id verticalRow = CreateRow("Anchors Editor Vertical Row", box);
        AddField(m_TopEditor, "T", &m_Value->top, verticalRow, { 0.f, 0.5f, 0.f, 1.f });
        AddField(m_BottomEditor, "B", &m_Value->bottom, verticalRow, { 0.5f, 1.f, 0.f, 1.f });

        if (params.entity != ecs::InvalidEntity && se::editor::util::AreAnchorsEditable(params.entity))
        {
            AddSnapButton(box, params.entity);
        }
    }

    void AnchorsEditor::Update()
    {
        m_LeftEditor.Update();
        m_RightEditor.Update();
        m_TopEditor.Update();
        m_BottomEditor.Update();
    }
}
