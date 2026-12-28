#include "ParticleRenderSystem.h"

#include "engine/Application.h"
#include "engine/asset/mesh/StaticMesh.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/particles/components/ParticleSystemComponent.h"
#include "engine/particles/util/ParticleUtil.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"

namespace se::particles::systems
{
    static const std::shared_ptr<render::MaterialInstance>& GetMaterial(const ParticleEmitter& emitter)
    {
        static std::map<std::string, std::shared_ptr<render::MaterialInstance>> materials = {};

        const std::string texturePath = util::GetTexturePath(emitter);
        auto& material = materials[texturePath];
        if (!material)
        {
            material = util::CreateParticleMaterial(texturePath);
        }

        return material;
    }

    ecs::SystemDeclaration ParticleRenderSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("ParticleRenderSystem")
                .WithComponent<const components::ParticleSystemComponent>()
                .WithSingletonComponent<const camera::ActiveCameraComponent>();
    }

    void ParticleRenderSystem::OnRender(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ParticleRenderSystem::OnRender");

        std::map<size_t, std::vector<util::ParticleRef>> particlesByGroup = {};
        const camera::ActiveCameraComponent* camera = nullptr;

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&particlesByGroup, &camera](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            const auto* particleComps = updateData.GetComponentArray<const components::ParticleSystemComponent>();
            camera = updateData.GetSingletonComponent<const camera::ActiveCameraComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& component = particleComps[i];
                if (component.emitters.empty() || !component.system.IsSet())
                {
                    continue;
                }

                const auto& system = component.system.GetAsset();
                if (!system)
                {
                    continue;
                }

#if SPARK_EDITOR
                const size_t renderGroup = Application::Get()->GetEditor()->GetRenderGroupForScene(*entities[i].scene);
#else
                const size_t renderGroup = render::Renderer::Get<render::Renderer>()->GetDefaultRenderGroup();
#endif

                auto& particles = particlesByGroup[renderGroup];
                const size_t emitterCount = std::min(component.emitters.size(), system->m_Emitters.size());
                for (size_t emitterIndex = 0; emitterIndex < emitterCount; ++emitterIndex)
                {
                    const auto& emitter = system->m_Emitters[emitterIndex];
                    if (!emitter.enabled)
                    {
                        continue;
                    }

                    for (const auto& particle : component.emitters[emitterIndex].particles)
                    {
                        particles.push_back({ .emitter = &emitter, .particle = &particle });
                    }
                }
            }
        });

        auto* renderer = render::Renderer::Get<render::Renderer>();
        for (const auto& [renderGroup, particles] : particlesByGroup)
        {
            if (particles.empty())
            {
                continue;
            }

            const util::ParticleBatch batch = util::BuildParticleBatch(particles, camera->view);
            const auto vertexBuffer = renderer->CreateVertexBuffer(batch.mesh);
            const auto indexBuffer = renderer->CreateIndexBuffer(batch.mesh);
            for (const auto& run : batch.runs)
            {
                const auto& material = GetMaterial(*run.emitter);
                material->SetUniform("view", 1, &camera->view, true);
                material->SetUniform("proj", 1, &camera->proj, true);
                renderer->Submit<render::commands::SubmitGeo>(renderGroup, material, vertexBuffer, indexBuffer, batch.centre, run.range);
            }
        }
    }
}
