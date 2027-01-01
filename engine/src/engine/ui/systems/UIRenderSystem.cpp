#include "UIRenderSystem.h"

#include "CodeEditorRenderSystem.h"
#include "CollapsingHeaderSystem.h"
#include "EditableTextSystem.h"
#include "NodeGraphRenderSystem.h"
#include "ImageRenderSystem.h"
#include "ScrollBoxRenderSystem.h"
#include "TextRenderSystem.h"
#include "engine/render/Renderer.h"
#include "engine/ui/components/RectTransformComponent.h"

namespace se::ui::systems
{
    size_t GetGroupForLayer(const UILayerKey& layer,
                            singleton_components::UIRenderComponent* rendComp,
                            [[maybe_unused]] const bool prefab)
    {
        auto renderer = render::Renderer::Get<render::Renderer>();
        auto& groups = prefab ? rendComp->PrefabLayerToRenderGroupMap : rendComp->LayerToRenderGroupMap;
        auto it = groups.find(layer);
        if (it == groups.end())
        {
            it = groups.insert(std::make_pair(layer, renderer->AllocRenderGroup(render::RenderStage::UI, layer.layer))).first;
#if SPARK_EDITOR
            if (!layer.editor && Application::Get()->HasEditorUI())
            {
                editor::Editor* editor = Application::Get()->GetEditor();
                renderer->SetFrameBuffer(it->second, prefab ? editor->GetAssetFrameBuffer() : editor->GetFrameBuffer());
            }
#endif
        }

        return it->second;
    }

    void RenderEntity(const ecs::Id& id,
                      singleton_components::UIRenderComponent* renderComp,
                      render::Renderer* renderer,
                      IWindow* window,
                      ecs::World* world,
                      const bool prefab)
    {
        if (renderComp->entityPreRenderCommands.contains(id))
        {
            for (const auto& renderCommand: renderComp->entityPreRenderCommands.at(id))
            {
                renderer->Submit(GetGroupForLayer(renderCommand.layer, renderComp, prefab), renderCommand.renderCmd);
            }

            renderComp->entityPreRenderCommands.at(id).clear();
        }

        if (renderComp->entityRenderCommands.contains(id))
        {
            for (const auto& renderCommand: renderComp->entityRenderCommands.at(id))
            {
                renderer->Submit(GetGroupForLayer(renderCommand.layer, renderComp, prefab), renderCommand.renderCmd);
            }

            renderComp->entityRenderCommands.at(id).clear();
        }

        for (const auto& child: world->GetChildren(id))
        {
            RenderEntity(child, renderComp, renderer, window, world, prefab);
        }

        if (renderComp->entityPostRenderCommands.contains(id))
        {
            for (const auto& renderCommand: renderComp->entityPostRenderCommands.at(id))
            {
                renderer->Submit(GetGroupForLayer(renderCommand.layer, renderComp, prefab), renderCommand.renderCmd);
            }

            renderComp->entityPostRenderCommands.at(id).clear();
        }
    }

    ecs::SystemDeclaration UIRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("UI Render System")
                    .WithComponent<const RootComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithSingletonComponent<singleton_components::UIRenderComponent>()
                    .WithDependency<ImageRenderSystem>()
                    .WithDependency<TextRenderSystem>()
                    .WithDependency<EditableTextSystem>()
                    .WithDependency<ScrollBoxRenderSystem>()
                    .WithDependency<CollapsingHeaderSystem>()
                    .WithDependency<CodeEditorRenderSystem>()
                    .WithDependency<NodeGraphRenderSystem>();
    }

    void UIRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        auto* app = Application::Get();
        auto* world = app->GetWorld();
        auto* primaryWindow = app->GetWindow();
        auto* renderer = render::Renderer::Get<render::Renderer>();
        auto* renderComp = results.updateData.GetSingletonComponent<singleton_components::UIRenderComponent>();

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [world, primaryWindow, renderer, renderComp](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();

            renderComp->LayerToRenderGroupMap.clear();
            renderComp->PrefabLayerToRenderGroupMap.clear();
    #if SPARK_EDITOR
            auto* editorRuntime = Application::Get()->GetEditor();
            renderComp->LayerToRenderGroupMap.insert(std::make_pair(UILayerKey(0), editorRuntime->GetOffscreenRenderGroup()));
            renderComp->LayerToRenderGroupMap.insert(std::make_pair(UILayerKey(0, true), renderer->GetDefaultRenderGroup()));
            const bool prefabMode = editorRuntime->GetModeManager().IsEditingAsset();
            if (prefabMode)
            {
                renderComp->PrefabLayerToRenderGroupMap.insert(std::make_pair(UILayerKey(0), editorRuntime->GetAssetRenderGroup()));
            }
    #else
            renderComp->LayerToRenderGroupMap.insert(std::make_pair(UILayerKey(0), renderer->GetDefaultRenderGroup()));
    #endif

            for (const auto& entity: entities)
            {
                bool prefab = false;
    #if SPARK_EDITOR
                prefab = prefabMode && *entity.scene == editorRuntime->GetModeManager().GetAssetScene();
    #endif
                RenderEntity(entity, renderComp, renderer, primaryWindow, world, prefab);
            }
        });

        renderComp->entityPreRenderCommands.clear();
        renderComp->entityRenderCommands.clear();
        renderComp->entityPostRenderCommands.clear();
    }
}
