#include "spark.h"

#include "SkinnedMeshUpdateSystem.h"
#include "engine/animation/util/PoseUtil.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/ecs/components/SkinnedMeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/geo/util/MeshUtil.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"
#include "engine/render/util/SkinningUtil.h"

using namespace se;
using namespace se::ecs::components;

namespace se::render::systems
{
    ecs::SystemDeclaration SkinnedMeshUpdateSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("SkinnedMeshUpdateSystem")
                    .WithComponent<TransformComponent>()
                    .WithComponent<SkinnedMeshComponent>()
                    .WithDependency<ecs::systems::RootTransformSystem>();
    }

    void SkinnedMeshUpdateSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("SkinnedMeshUpdateSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* meshes = updateData.GetComponentArray<SkinnedMeshComponent>();
            auto* transforms = updateData.GetComponentArray<TransformComponent>();

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                auto& mesh = meshes[i];
                auto& transform = transforms[i];

                if (!mesh.model.IsSet())
                {
                    continue;
                }

                const auto& model = mesh.model.GetAsset();
                if (!model || model->GetMesh().vertices.empty())
                {
                    continue;
                }

                if (!mesh.vertexBuffer || model->GetVertexBuffer() != mesh.vertexBuffer)
                {
                    const auto& skinnedMesh = model->GetMesh();
                    {
                        const std::lock_guard lock(model->GetBufferMutex());
                        if (!model->GetVertexBuffer())
                        {
                            auto* renderer = Renderer::Get<Renderer>();
                            const auto vertexBuffer = renderer->CreateVertexBuffer(skinnedMesh);
                            const auto indexBuffer = renderer->CreateIndexBuffer(skinnedMesh);
                            model->SetBuffers(vertexBuffer, indexBuffer);
                        }
                    }
                    mesh.vertexBuffer = model->GetVertexBuffer();
                    mesh.indexBuffer = model->GetIndexBuffer();
                    mesh.obb = geo::util::GetMeshOBB(skinnedMesh.obb, skinnedMesh.vertices);
                    animation::util::EvaluatePose(model->GetBones(), {}, mesh.boneMatrices);
                }

                bool isOutOfDate = !mesh.materialInstance;
                if (!isOutOfDate && mesh.materialInstanceAsset.IsSet())
                {
                    isOutOfDate = mesh.materialInstance != mesh.materialInstanceAsset.GetAsset();
                }
                else if (!isOutOfDate && mesh.materialAsset.IsSet())
                {
                    isOutOfDate = mesh.materialInstance->GetMaterial() != mesh.materialAsset.GetAsset();
                }

                if (isOutOfDate)
                {
                    std::shared_ptr<MaterialInstance> instance = nullptr;
                    if (mesh.materialInstanceAsset.IsSet())
                    {
                        instance = mesh.materialInstanceAsset.GetAsset();
                    }
                    else if (mesh.materialAsset.IsSet())
                    {
                        instance = std::make_shared<MaterialInstance>(mesh.materialAsset);
                    }
                    else if (model->HasMaterial())
                    {
                        instance = std::make_shared<MaterialInstance>(model->GetMaterialReference());
                    }

                    if (instance && !util::MaterialUsesSkinning(*instance->GetMaterial()))
                    {
                        if (!mesh.materialInstance)
                        {
                            debug::Log::Error("SkinnedMeshComponent: material '{}' does not support skinning.", instance->GetMaterial()->m_Path);
                        }
                        instance = nullptr;
                    }
                    mesh.materialInstance = instance;
                }

                transform.obb = geo::OBB::FromExtentsAndTransform(mesh.obb.extents,
                                                                  transform.worldTransform,
                                                                  mesh.obb.center);
            }
        });
    }
}
