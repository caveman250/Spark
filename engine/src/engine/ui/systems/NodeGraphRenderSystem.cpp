#include "NodeGraphRenderSystem.h"

#include "NodeGraphSystem.h"
#include "engine/Application.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/Material.h"
#include "engine/render/RenderCommand.h"
#include "engine/render/Renderer.h"
#include "engine/ui/components/NodeGraphComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/singleton_components/UIRenderComponent.h"
#include "engine/ui/util/NodeGraphLayout.h"
#include "engine/ui/util/NodeGraphMesh.h"
#include "platform/IWindow.h"

namespace se::ui::systems
{
    ecs::SystemDeclaration NodeGraphRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Node Graph Render System")
                    .WithComponent<components::NodeGraphComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<const components::WidgetComponent>()
                    .WithSingletonComponent<singleton_components::UIRenderComponent>()
                    .WithDependency<NodeGraphSystem>();
    }

    void NodeGraphRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("NodeGraphRenderSystem::OnRender");

        auto* renderer = render::Renderer::Get<render::Renderer>();
        const auto* window = Application::Get()->GetWindow();
        math::Vec2 windowSize = { static_cast<float>(window->GetWidth()), static_cast<float>(window->GetHeight()) };

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [renderer, &windowSize](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* graphs = updateData.GetComponentArray<components::NodeGraphComponent>();
            const auto* transforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            auto* renderComp = updateData.GetSingletonComponent<singleton_components::UIRenderComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& graph = graphs[i];
                const auto& transform = transforms[i];
                const auto& widget = widgets[i];

                const auto metrics = util::GetNodeGraphMetrics(graph);
                if (!metrics || widget.visibility != Visibility::Visible || widget.parentVisibility != Visibility::Visible ||
                    transform.rect.size.x <= 0 || transform.rect.size.y <= 0)
                {
                    continue;
                }

                if (graph.meshDirty || graph.lastRect.size != transform.rect.size)
                {
                    util::BuildNodeGraphMeshes(graph, *metrics, transform.rect.size);
                    graph.meshDirty = false;
                    graph.lastRect = transform.rect;
                }

                const UILayerKey key(transform.layer, ecs::IsEditorEntity(entity));
                renderComp->mutex.lock();
                renderComp->entityPreRenderCommands[entity].push_back(
                    UIRenderCommand(renderer->AllocRenderCommand<render::commands::PushScissor>(transform.rect), key));

                math::Vec2 pos = transform.rect.topLeft;
                for (auto& layer : graph.layers)
                {
                    if (!layer.visible)
                    {
                        continue;
                    }
                    if (!layer.material || (layer.isText && layer.materialPixelSize != metrics->pixelSize))
                    {
                        layer.material = util::CreateNodeGraphMaterial(graph, layer.isText, metrics->pixelSize);
                        layer.materialPixelSize = metrics->pixelSize;
                    }

                    layer.material->SetUniform("pos", 1, &pos);
                    layer.material->SetUniform("screenSize", 1, &windowSize);
                    if (layer.isText)
                    {
                        math::Vec3 colour = { layer.colour.x, layer.colour.y, layer.colour.z };
                        layer.material->SetUniform("textColour", 1, &colour);
                    }
                    else
                    {
                        layer.material->SetUniform("uniform_color", 1, &layer.colour);
                    }

                    const auto command = renderer->AllocRenderCommand<render::commands::SubmitUI>(layer.material, layer.vertBuffer, layer.indexBuffer);
                    renderComp->entityRenderCommands[entity].push_back(UIRenderCommand(command, key));
                }

                renderComp->entityPostRenderCommands[entity].push_back(
                    UIRenderCommand(renderer->AllocRenderCommand<render::commands::PopScissor>(), key));
                renderComp->mutex.unlock();
            }
        });
    }
}
