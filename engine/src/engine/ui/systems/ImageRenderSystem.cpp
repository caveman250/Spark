#include "spark.h"

#include "engine/ecs/components/MeshComponent.h"
#include "engine/ui/singleton_components/UIRenderComponent.h"
#include "ImageRenderSystem.h"

#include "engine/Application.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/Renderer.h"
#include "engine/render/VertexBuffer.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/util/MeshUtil.h"
#include "platform/IWindow.h"

using namespace se;
using namespace se::ecs::components;

namespace se::ui::systems
{
    ecs::SystemDeclaration ImageRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Image Render System")
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<components::ImageComponent>()
                    .WithComponent<const components::WidgetComponent>()
                    .WithSingletonComponent<singleton_components::UIRenderComponent>();
    }

    void ImageRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ImageRenderSystem::OnRender");

        auto app = Application::Get();
        auto renderer = render::Renderer::Get<render::Renderer>();
        auto window = app->GetWindow();
        auto updateMode = renderer->SupportsMultiThreadedRendering() ? ecs::UpdateMode::MultiThreaded : ecs::UpdateMode::SingleThreaded;

        ecs::ForEachArcheType(results, updateMode, false, [renderer, window](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            const auto* widgetComps = updateData.GetComponentArray<const components::WidgetComponent>();
            const auto* transformComps = updateData.GetComponentArray<const components::RectTransformComponent>();
            auto* imageComps = updateData.GetComponentArray<components::ImageComponent>();
            auto* renderComp = updateData.GetSingletonComponent<singleton_components::UIRenderComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                const auto& widget = widgetComps[i];
                const auto& transform = transformComps[i];
                if (widget.visibility != Visibility::Visible || widget.parentVisibility != Visibility::Visible)
                {
                    continue;
                }

                auto& image = imageComps[i];

                if (!image.materialInstance && image.texture.IsSet())
                {
                    image.materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/ui_alpha_texture.sass");
                }

                if (image.texture.GetAssetPath() != image.lastTexturePath)
                {
                    image.materialInstance->SetUniform("Texture", 1, &image.texture);
                    image.lastTexturePath = image.texture.GetAssetPath();
                }

                if (image.materialInstance)
                {
                    const bool materialChanged = image.materialInstance.get() != image.lastMaterialInstance;
                    const float contentScale = window->GetContentScale();
                    if (transform.rect.topLeft != image.lastRect.topLeft ||
                        materialChanged)
                    {
                        auto floatVec = math::Vec2(transform.rect.topLeft);
                        image.materialInstance->SetUniform("pos", 1, &floatVec);
                    }

                    if (transform.rect.size != image.lastRect.size ||
                        contentScale != image.lastContentScale ||
                        materialChanged)
                    {
                        const auto rectSize = math::Vec2(transform.rect.size);
                        image.materialInstance->SetUniform("rectSize", 1, &rectSize, true);
                        image.materialInstance->SetUniform("contentScale", 1, &contentScale, true);
                    }

                    if (!image.vertBuffer || image.lastRect.size != transform.rect.size)
                    {
                        asset::StaticMesh mesh = util::CreateRectMesh(transform.rect);
                        image.vertBuffer = renderer->CreateVertexBuffer(mesh);
                        image.indexBuffer = renderer->CreateIndexBuffer(mesh);
                    }

                    image.lastRect = transform.rect;
                    image.lastContentScale = contentScale;
                    image.lastMaterialInstance = image.materialInstance.get();

                    math::Vec2 windowSize = ecs::IsEditorEntity(entity) ?
                         math::IntVec2(window->GetWidth(), window->GetHeight()) :
                         Application::Get()->GetGameViewportSize();

                    const math::Vec2* screenSizeUniform = image.materialInstance->GetUniform<math::Vec2>("screenSize");
                    if (!screenSizeUniform || *screenSizeUniform != windowSize)
                    {
                        image.materialInstance->SetUniform("screenSize", 1, &windowSize);
                    }

                    auto command = renderer->AllocRenderCommand<render::commands::SubmitUI>(image.materialInstance, image.vertBuffer,
                                                                 image.indexBuffer);
                    renderComp->mutex.lock();
                    renderComp->entityRenderCommands[entity].push_back(UIRenderCommand(command, UILayerKey(transform.layer, ecs::IsEditorEntity(entity))));
                    renderComp->mutex.unlock();
                }
            }
        });
    }
}
