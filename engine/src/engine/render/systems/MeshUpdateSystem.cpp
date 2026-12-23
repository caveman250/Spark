#include "spark.h"

#include "MeshUpdateSystem.h"
#include "engine/asset/mesh/Model.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/geo/util/MeshUtil.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"
#include "engine/render/util/SkinningUtil.h"
#include "engine/render/VertexBuffer.h"
#if SPARK_EDITOR
#include "engine/render/singleton_components/MeshRenderComponent.h"
#endif

using namespace se;
using namespace se::ecs::components;

namespace se::render::systems
{
    ecs::SystemDeclaration MeshUpdateSystem::GetSystemDeclaration()
    {
        auto decl = ecs::SystemDeclaration("MeshUpdateSystem")
                        .WithComponent<TransformComponent>()
                        .WithComponent<MeshComponent>()
                        .WithDependency<ecs::systems::RootTransformSystem>();
#if SPARK_EDITOR
        decl.WithSingletonComponent<const singleton_components::MeshRenderComponent>();
#endif
        return decl;
    }

    void MeshUpdateSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("MeshUpdateSystem::OnUpdate");
        const auto renderer = Renderer::Get<Renderer>();
        const auto updateMode = renderer->SupportsMultiThreadedRendering() ? ecs::UpdateMode::MultiThreaded : ecs::UpdateMode::SingleThreaded;

        ecs::ForEachArcheType(results, updateMode, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* meshes = updateData.GetComponentArray<MeshComponent>();
            auto* transforms = updateData.GetComponentArray<TransformComponent>();

#if SPARK_EDITOR
            const auto* meshRenderComp = updateData.GetSingletonComponent<const singleton_components::MeshRenderComponent>();
#endif

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                auto& mesh = meshes[i];
                auto& transform = transforms[i];
                bool buffersValid = static_cast<bool>(mesh.vertexBuffer);

#if SPARK_EDITOR
                if (std::ranges::contains(meshRenderComp->invalidatedMeshAssets, mesh.model))
                {
                    buffersValid = false;
                }
#endif

                if (buffersValid && mesh.model.IsSet() && mesh.model.GetAsset()->GetVertexBuffer() != mesh.vertexBuffer)
                {
                    buffersValid = false;
                }

                if (!buffersValid)
                {
                    SPARK_PROFILE_BEGIN_BLOCK("Create Buffers")
                    if (!mesh.model.IsSet())
                    {
                        continue;
                    }

                    const auto& modelAsset = mesh.model.GetAsset();
                    const auto& vertBuffer = modelAsset->GetVertexBuffer();
                    const auto& indexBuffer = modelAsset->GetIndexBuffer();

                    if (!vertBuffer)
                    {
                        modelAsset->LockBufferMutex(true);
                        const auto& staticMesh = modelAsset->GetMesh();
                        auto* renderer = Renderer::Get<Renderer>();
                        const auto newVertBuffer = renderer->CreateVertexBuffer(staticMesh);
                        modelAsset->SetVertexBuffer(newVertBuffer);
                        const auto newIndexBuffer = renderer->CreateIndexBuffer(staticMesh);
                        modelAsset->SetIndexBuffer(newIndexBuffer);
                        modelAsset->LockBufferMutex(false);

                        mesh.vertexBuffer = newVertBuffer;
                        mesh.indexBuffer = newIndexBuffer;
                        mesh.obb = geo::util::GetMeshOBB(staticMesh.obb, staticMesh.vertices);
                    }
                    else
                    {
                        mesh.vertexBuffer = vertBuffer;
                        mesh.indexBuffer = indexBuffer;
                        const auto& staticMesh = modelAsset->GetMesh();
                        mesh.obb = geo::util::GetMeshOBB(staticMesh.obb, staticMesh.vertices);
                    }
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
                    SPARK_PROFILE_BEGIN_BLOCK("Create Material Instance")
                    if (mesh.materialInstanceAsset.IsSet())
                    {
                        mesh.materialInstance = mesh.materialInstanceAsset.GetAsset();
                    }
                    else if (mesh.materialAsset.IsSet())
                    {
                        mesh.materialInstance = std::make_shared<MaterialInstance>(mesh.materialAsset);
                    }
                    else if (mesh.model.IsSet() && mesh.model.GetAsset()->HasMaterial())
                    {
                        mesh.materialInstance = std::make_shared<MaterialInstance>(mesh.model.GetAsset()->GetMaterialReference());
                    }

                    if (mesh.materialInstance && util::MaterialUsesSkinning(*mesh.materialInstance->GetMaterial()))
                    {
                        debug::Log::Error("MeshComponent: material '{}' requires a skinned mesh.", mesh.materialInstance->GetMaterial()->m_Path);
                        mesh.materialInstance = nullptr;
                    }
                }

                transform.obb = geo::OBB::FromExtentsAndTransform(mesh.obb.extents,
                                                                  transform.worldTransform,
                                                                  mesh.obb.center);
            }
        });
    }
}