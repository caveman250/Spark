#include "TreeNodeSystem.h"
#include "UIMouseInputSystem.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/TreeNodeComponent.h"
#include "engine/ui/components/TreeViewComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"

namespace se::ui::systems
{
    ecs::SystemDeclaration TreeNodeSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Tree Node System")
                    .WithComponent<components::TreeNodeComponent>()
                    .WithComponent<components::MouseInputComponent>()
                    .WithComponent<components::ImageComponent>()
                    .WithSingletonComponent<const input::InputComponent>()
                    .WithHeirachyQuery<components::TreeViewComponent>()
                    .WithHeirachyQuery<components::RectTransformComponent>()
                    .WithHeirachyQuery<const components::WidgetComponent>()
                    .WithDependency<UIMouseInputSystem>();
    }

    void TreeNodeSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("TreeNodeSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [this](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            const auto* inputComp = updateData.GetSingletonComponent<const input::InputComponent>();
            auto* treeNodes = updateData.GetComponentArray<components::TreeNodeComponent>();
            auto* mouseEventComps = updateData.GetComponentArray<components::MouseInputComponent>();
            auto* images = updateData.GetComponentArray<components::ImageComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& treeNode = treeNodes[i];
                auto& eventComp = mouseEventComps[i];

                components::TreeViewComponent* treeView = nullptr;
                const auto declaration = ecs::HeirachyQueryDeclaration()
                    .WithComponent<components::TreeViewComponent>();
                RunHeirachyQuery(treeNode.treeView, declaration, [&treeView](const ecs::SystemUpdateData& treeViewData)
                {
                    treeView = treeViewData.GetComponentArray<components::TreeViewComponent>();
                    return false;
                });

                for (const auto& mouseEvent : eventComp.mouseEvents)
                {
                    if (mouseEvent.button == input::MouseButton::Left)
                    {
                        if (mouseEvent.state == input::KeyState::Up && treeNode.selectable)
                        {
                            if (treeView)
                            {
                                treeView->selectedNodes = { entity };
                            }
                            treeNode.onSelected.Broadcast();
                        }
                    }
                    else if (mouseEvent.button == input::MouseButton::Right)
                    {
                        const bool forSelection = treeView && treeView->selectedNodes.size() > 1 &&
                            std::ranges::contains(treeView->selectedNodes, entity);
                        const auto& options = forSelection ? treeView->selectionContextOptions : treeNode.contextOptions;
                        if (mouseEvent.state == input::KeyState::Up && !options.empty())
                        {
                            util::ContextMenuParams params = {
                                .fontSize = 14,
                                .mousePos = { inputComp->mouseX, inputComp->mouseY },
                                .scene = *entity.scene,
                                .options = options,
                                .system = this
                            };

                            util::CreateContextMenu(params);
                        }
                    }
                }

                if (treeView && std::ranges::contains(treeView->selectedNodes, entity))
                {
                    if (!treeNode.selectedMaterial)
                    {
                        treeNode.selectedMaterial = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_tree_selected.sass");
                    }
                    images[i].materialInstance = treeNode.selectedMaterial;
                }
                else if (eventComp.hovered && treeNode.selectable)
                {
                    if (!treeNode.hoveredMaterial)
                    {
                        treeNode.hoveredMaterial = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_tree_hovered.sass");
                    }
                    images[i].materialInstance = treeNode.hoveredMaterial;
                }
                else
                {
                    images[i].materialInstance = nullptr;
                }
            }
        });
    }
}
