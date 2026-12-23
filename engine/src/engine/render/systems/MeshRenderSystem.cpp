#include "spark.h"

#include "MeshRenderSystem.h"
#include "MeshUpdateSystem.h"
#include "ShadowRenderSystem.h"
#include "engine/Application.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/SkinnedMeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"
#include "engine/render/singleton_components/MeshRenderComponent.h"

using namespace se;
using namespace se::ecs::components;

namespace se::render::systems
{
    ecs::SystemDeclaration MeshRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("MeshRenderSystem")
                    .WithComponent<const TransformComponent>()
                    .WithVariantComponent<MeshComponent, SkinnedMeshComponent>(ecs::ComponentMutability::Immutable)
                    .WithSingletonComponent<const camera::ActiveCameraComponent>()
                    .WithSingletonComponent<singleton_components::MeshRenderComponent>()
                    .WithDependency<ShadowRenderSystem>();
    }

    void MeshRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("MeshRenderSystem::OnRender");
        auto renderer = Renderer::Get<Renderer>();
        const auto updateMode = renderer->SupportsMultiThreadedRendering() ? ecs::UpdateMode::MultiThreaded : ecs::UpdateMode::SingleThreaded;

        ecs::ForEachArcheType(results, updateMode, false, [renderer](const ecs::SystemUpdateData& updateData)
        {
            const auto* transforms = updateData.GetComponentArray<const TransformComponent>();
            auto* meshRenderComp = updateData.GetSingletonComponent<singleton_components::MeshRenderComponent>();
            const auto* camera = updateData.GetSingletonComponent<const camera::ActiveCameraComponent>();

#if SPARK_EDITOR
            auto* editor = Application::Get()->GetEditor();
            const size_t defaultRenderGroup = editor->GetOffscreenRenderGroup();
#else
            const size_t defaultRenderGroup = renderer->GetDefaultRenderGroup();
#endif

            const auto& entities = updateData.GetEntities();
            std::visit([&](auto* meshes)
            {
                for (size_t i = 0; i < entities.size(); ++i)
                {
                    const auto& transform = transforms[i];
                    const auto& meshComp = meshes[i];

                    if (!meshComp.visible)
                    {
                        continue;
                    }

                    if (const auto& material = meshComp.materialInstance)
                    {
                        SPARK_PROFILE_BEGIN_BLOCK("Set Uniforms")

                        math::Mat4 inverseModel = transform.worldTransform;
                        inverseModel = math::Inverse(inverseModel);
                        material->SetUniform("inverseModel", 1, &inverseModel, true);

                        if (material->GetMaterial()->GetRenderState().lit)
                        {
                            material->SetUniform("viewPos", 1, &camera->pos);
                        }

                        material->SetUniform("model", 1, &transform.worldTransform, true);
                        material->SetUniform("view", 1, &camera->view, true);
                        material->SetUniform("proj", 1, &camera->proj, true);

                        if constexpr (std::is_same_v<std::decay_t<decltype(meshComp)>, SkinnedMeshComponent>)
                        {
                            if (!meshComp.boneMatrices.empty())
                            {
                                material->SetUniform("boneMatrices", static_cast<int>(meshComp.boneMatrices.size()), meshComp.boneMatrices.data(), true);
                            }
                        }
                    }

                    size_t baseRenderGroup = defaultRenderGroup;
#if SPARK_EDITOR
                    const ecs::Id& scene = *entities[i].scene;
                    if (scene == editor->GetPrefabEditorScene() ||
                        (scene == editor->GetEditorScene() && editor->GetMode() == editor::EditorMode::Prefab))
                    {
                        baseRenderGroup = editor->GetPrefabRenderGroup();
                    }
#endif
                    if (meshComp.renderLayer != 0)
                    {
                        meshRenderComp->mutex.lock();
                        singleton_components::MeshRenderComponent::LayerKey key = std::make_pair(meshComp.renderLayer, baseRenderGroup);
                        auto it = meshRenderComp->layerRenderGroups.find(key);
                        if (it == meshRenderComp->layerRenderGroups.end())
                        {
                            it = meshRenderComp->layerRenderGroups.insert(std::make_pair(key, renderer->AllocRenderGroup(render::RenderStage::Main3D, meshComp.renderLayer))).first;

                            const auto& fb = renderer->GetFrameBuffer(baseRenderGroup);
                            if (fb)
                            {
                                renderer->SetFrameBuffer(it->second, fb);
                            }
                        }
                        meshRenderComp->mutex.unlock();

                        baseRenderGroup = it->second;
                    }

                    if (meshComp.materialInstance && meshComp.vertexBuffer && meshComp.indexBuffer)
                    {
                        renderer->Submit<commands::SubmitGeo>(baseRenderGroup, meshComp.materialInstance, meshComp.vertexBuffer, meshComp.indexBuffer, transform.pos);
                    }
                }
            }, updateData.GetVariantComponentArray<const MeshComponent, const SkinnedMeshComponent>());
        });
    }
}