#include "EditorUIPickSystem.h"

#include "RotationGizmoSystem.h"
#include "TranslationGizmoSystem.h"
#include "editor/GizmoManager.h"
#include "editor/singleton_components/EditorPickComponent.h"
#include "editor/util/ViewportUtil.h"
#include "engine/Application.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/input/InputComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::editor::systems
{
    namespace
    {
        struct PickableWidget
        {
            se::ui::Rect rect = {};
            int layer = 0;
            bool visible = false;
        };

        struct UIHit
        {
            ecs::Id entity = ecs::InvalidEntity;
            int layer = std::numeric_limits<int>::min();
        };

        bool IsDrawn(ecs::World* world, const ecs::Id& entity)
        {
            return world->HasComponent<se::ui::components::ImageComponent>(entity) ||
                   world->HasComponent<se::ui::components::TextComponent>(entity) ||
                   world->HasComponent<se::ui::components::EditableTextComponent>(entity);
        }

        void FindTopmostWidget(ecs::World* world,
                               const std::unordered_map<ecs::Id, PickableWidget>& widgets,
                               const ecs::Id& entity,
                               const ecs::Id& selectableAncestor,
                               const math::IntVec2& mousePos,
                               UIHit& hit)
        {
            const ecs::Id selectable = ecs::IsEditorEntity(entity) || ecs::IsPrefabChild(entity) ? selectableAncestor : entity;
            const auto widget = widgets.find(entity);
            const bool containsMouse = widget != widgets.end() && widget->second.rect.Contains(mousePos);

            if (containsMouse &&
                widget->second.visible &&
                selectable != ecs::InvalidEntity &&
                widget->second.layer >= hit.layer &&
                IsDrawn(world, entity))
            {
                hit = { selectable, widget->second.layer };
            }

            if (!containsMouse && world->HasComponent<se::ui::components::ScrollBoxComponent>(entity))
            {
                return;
            }

            for (const auto& child : world->GetChildren(entity))
            {
                FindTopmostWidget(world, widgets, child, selectable, mousePos, hit);
            }
        }
    }

    ecs::SystemDeclaration EditorUIPickSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration()
            .WithComponent<const se::ui::components::RectTransformComponent>()
            .WithComponent<const se::ui::components::WidgetComponent>()
            .WithSingletonComponent<input::InputComponent>()
            .WithSingletonComponent<singleton_components::EditorPickComponent>()
            .WithDependency<TranslationGizmoSystem>()
            .WithDependency<RotationGizmoSystem>();
    }

    void EditorUIPickSystem::OnUpdate(const ecs::QueryResults& results)
    {
        auto editor = Application::Get()->GetEditor();
        const std::optional<math::IntVec2> dragAreaClick = editor->GetGizmoManager().TakeUIClick();
        if (editor->InGameMode() || !editor->IsGameUIVisible())
        {
            return;
        }

        auto* inputComp = results.updateData.GetSingletonComponent<input::InputComponent>();
        const bool pressed = std::ranges::any_of(inputComp->mouseEvents, [](const input::MouseEvent& mouseEvent)
        {
            return mouseEvent.button == input::MouseButton::Left && mouseEvent.state == input::KeyState::Down;
        });

        if (!pressed && !dragAreaClick)
        {
            return;
        }

        const math::IntVec2 screenPos = dragAreaClick.value_or(math::IntVec2(inputComp->mouseX, inputComp->mouseY));
        if (!util::PosWithinViewport(screenPos.x, screenPos.y))
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const math::IntVec2 mousePos = util::ScreenSpaceToGameViewportSpace(screenPos.x, screenPos.y);
        std::unordered_map<ecs::Id, PickableWidget> widgets = {};
        std::vector<ecs::Id> roots = {};

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [editor, world, &widgets, &roots](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            const auto* transforms = updateData.GetComponentArray<const se::ui::components::RectTransformComponent>();
            const auto* widgetComps = updateData.GetComponentArray<const se::ui::components::WidgetComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                const bool inPrefabScene = *entity.scene == editor->GetModeManager().GetAssetScene();
                if (*entity.scene == editor->GetEditorScene() || inPrefabScene != (editor->GetModeManager().IsEditingAsset()))
                {
                    continue;
                }

                const bool visible = widgetComps[i].visibility == se::ui::Visibility::Visible &&
                                     widgetComps[i].parentVisibility == se::ui::Visibility::Visible;
                widgets[entity] = { transforms[i].rect, transforms[i].layer, visible };

                if (world->HasComponent<ecs::components::RootComponent>(entity))
                {
                    roots.push_back(entity);
                }
            }
        });

        UIHit hit = {};
        for (const auto& root : roots)
        {
            FindTopmostWidget(world, widgets, root, ecs::InvalidEntity, mousePos, hit);
        }

        if (hit.entity != ecs::InvalidEntity)
        {
            auto* pickComp = results.updateData.GetSingletonComponent<singleton_components::EditorPickComponent>();
            pickComp->results.push_back({ .entity = hit.entity, .isUI = true });
        }
    }
}
