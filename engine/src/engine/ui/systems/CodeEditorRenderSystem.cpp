#include "CodeEditorRenderSystem.h"

#include "CodeEditorSystem.h"
#include "SslHighlightSystem.h"
#include "engine/Application.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/RenderCommand.h"
#include "engine/render/Renderer.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/singleton_components/UIRenderComponent.h"
#include "engine/ui/util/CodeEditorLayout.h"
#include "engine/ui/util/CodeEditorMesh.h"
#include "platform/IWindow.h"

namespace se::ui::systems
{
    ecs::SystemDeclaration CodeEditorRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Code Editor Render System")
                    .WithComponent<components::CodeEditorComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<const components::WidgetComponent>()
                    .WithSingletonComponent<singleton_components::UIRenderComponent>()
                    .WithDependency<CodeEditorSystem>()
                    .WithDependency<SslHighlightSystem>();
    }

    void CodeEditorRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("CodeEditorRenderSystem::OnRender");

        auto* renderer = render::Renderer::Get<render::Renderer>();
        const auto* window = Application::Get()->GetWindow();
        math::Vec2 windowSize = { static_cast<float>(window->GetWidth()), static_cast<float>(window->GetHeight()) };

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [renderer, &windowSize](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* editors = updateData.GetComponentArray<components::CodeEditorComponent>();
            const auto* transforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            auto* renderComp = updateData.GetSingletonComponent<singleton_components::UIRenderComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                auto& editor = editors[i];
                const auto& transform = transforms[i];
                const auto& widget = widgets[i];

                const auto metrics = util::GetCodeEditorMetrics(editor);
                if (!metrics || widget.visibility != Visibility::Visible || widget.parentVisibility != Visibility::Visible ||
                    transform.rect.size.x <= 0 || transform.rect.size.y <= 0)
                {
                    continue;
                }

                if (editor.meshDirty || editor.lastRect.size != transform.rect.size)
                {
                    util::ClampCodeScroll(editor, *metrics, transform.rect);
                    util::BuildCodeEditorMeshes(editor, *metrics, transform.rect);
                    editor.meshDirty = false;
                    editor.lastRect = transform.rect;
                }

                const UILayerKey key(transform.layer, ecs::IsEditorEntity(entity));
                renderComp->mutex.lock();
                renderComp->entityPreRenderCommands[entity].push_back(
                    UIRenderCommand(renderer->AllocRenderCommand<render::commands::PushScissor>(transform.rect), key));

                math::Vec2 pos = transform.rect.topLeft;
                for (auto& layer : editor.layers)
                {
                    if (!layer.visible)
                    {
                        continue;
                    }
                    if (!layer.material || (layer.isText && layer.materialPixelSize != metrics->pixelSize))
                    {
                        layer.material = util::CreateCodeEditorMaterial(editor, layer.isText, metrics->pixelSize);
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
