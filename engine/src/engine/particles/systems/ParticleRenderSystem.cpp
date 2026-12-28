#include "ParticleRenderSystem.h"

#include "engine/Application.h"
#include "engine/asset/mesh/StaticMesh.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/particles/components/ParticleSystemComponent.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/Renderer.h"

namespace se::particles::systems
{
    static const std::shared_ptr<render::MaterialInstance>& GetMaterial(const ParticleEmitter& emitter)
    {
        static std::map<std::pair<ParticleBlend, std::string>, std::shared_ptr<render::MaterialInstance>> materials = {};

        const std::string texturePath = emitter.texture.IsSet()
            ? emitter.texture.GetAssetPath()
            : "/engine_assets/textures/particle_soft.sass";

        auto& material = materials[{ emitter.blend, texturePath }];
        if (!material)
        {
            const asset::AssetReference<render::Material> materialAsset = emitter.blend == ParticleBlend::Additive
                ? "/engine_assets/materials/M_ParticleAdditive.sass"
                : "/engine_assets/materials/M_ParticleAlpha.sass";
            material = std::make_shared<render::MaterialInstance>(materialAsset);
            const asset::AssetReference<asset::Texture> texture = texturePath;
            material->SetUniform("Texture", 1, &texture);
        }

        return material;
    }

    static asset::StaticMesh BuildMesh(const ParticleEmitter& emitter,
                                       const std::vector<Particle>& particles,
                                       const camera::ActiveCameraComponent& camera,
                                       math::Vec3& outCentre)
    {
        const math::Vec3 cameraRight(camera.view[0].x, camera.view[1].x, camera.view[2].x);
        const math::Vec3 cameraUp(camera.view[0].y, camera.view[1].y, camera.view[2].y);

        std::vector<std::pair<float, const Particle*>> sorted;
        sorted.reserve(particles.size());
        outCentre = {};
        for (const auto& particle : particles)
        {
            sorted.emplace_back(math::MagnitudeSquared(particle.pos - camera.pos), &particle);
            outCentre += particle.pos;
        }
        outCentre /= static_cast<float>(particles.size());
        std::ranges::sort(sorted, std::greater{}, &std::pair<float, const Particle*>::first);

        asset::StaticMesh mesh = {};
        mesh.vertices.reserve(particles.size() * 4);
        mesh.uvs.reserve(particles.size() * 4);
        mesh.colours.reserve(particles.size() * 4);
        mesh.indices.reserve(particles.size() * 6);

        for (const auto& particle : sorted | std::views::values)
        {
            const float t = std::clamp(particle->age / particle->lifetime, 0.f, 1.f);
            const float halfSize = 0.5f * particle->sizeScale * std::lerp(emitter.startSize, emitter.endSize, t);
            const math::Vec3 colour = emitter.startColour + (emitter.endColour - emitter.startColour) * t;
            const math::Vec4 vertexColour(colour.x, colour.y, colour.z, std::lerp(emitter.startAlpha, emitter.endAlpha, t));

            const float angle = math::Radians(particle->rotation);
            const math::Vec3 right = (cameraRight * std::cos(angle) + cameraUp * std::sin(angle)) * halfSize;
            const math::Vec3 up = (cameraUp * std::cos(angle) - cameraRight * std::sin(angle)) * halfSize;

            const auto first = static_cast<uint32_t>(mesh.vertices.size());
            mesh.vertices.insert(mesh.vertices.end(), {
                particle->pos - right - up,
                particle->pos + right - up,
                particle->pos + right + up,
                particle->pos - right + up });
            mesh.uvs.insert(mesh.uvs.end(), { math::Vec2(0.f, 0.f), math::Vec2(1.f, 0.f), math::Vec2(1.f, 1.f), math::Vec2(0.f, 1.f) });
            mesh.colours.insert(mesh.colours.end(), 4, vertexColour);
            mesh.indices.insert(mesh.indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });
        }

        return mesh;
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

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* renderer = render::Renderer::Get<render::Renderer>();
            const auto& entities = updateData.GetEntities();
            const auto* particleComps = updateData.GetComponentArray<const components::ParticleSystemComponent>();
            const auto* camera = updateData.GetSingletonComponent<const camera::ActiveCameraComponent>();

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
                const size_t renderGroup = renderer->GetDefaultRenderGroup();
#endif

                const size_t emitterCount = std::min(component.emitters.size(), system->m_Emitters.size());
                for (size_t emitterIndex = 0; emitterIndex < emitterCount; ++emitterIndex)
                {
                    const auto& emitter = system->m_Emitters[emitterIndex];
                    const auto& particles = component.emitters[emitterIndex].particles;
                    if (!emitter.enabled || particles.empty())
                    {
                        continue;
                    }

                    math::Vec3 centre = {};
                    const asset::StaticMesh mesh = BuildMesh(emitter, particles, *camera, centre);
                    const auto& material = GetMaterial(emitter);
                    material->SetUniform("view", 1, &camera->view, true);
                    material->SetUniform("proj", 1, &camera->proj, true);
                    renderer->Submit<render::commands::SubmitGeo>(renderGroup,
                                                                  material,
                                                                  renderer->CreateVertexBuffer(mesh),
                                                                  renderer->CreateIndexBuffer(mesh),
                                                                  centre);
                }
            }
        });
    }
}
