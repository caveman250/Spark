#include "ParticleUpdateSystem.h"

#include "engine/Application.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/particles/components/ParticleSystemComponent.h"

#include <random>

using namespace se::ecs::components;

namespace se::particles::systems
{
    static constexpr float MaxTimeStep = 0.1f;
    static constexpr int MaxParticlesPerEmitter = 4096;

    static float RandomRange(const float min, const float max)
    {
        static thread_local std::mt19937 generator(std::random_device{}());
        return min + (max - min) * std::uniform_real_distribution(0.f, 1.f)(generator);
    }

    static math::Vec3 RandomDirectionInCone(const math::Vec3& direction, const float angleDegrees)
    {
        const math::Vec3 axis = math::MagnitudeSquared(direction) > 1e-6f
            ? math::Normalized(direction)
            : math::Vec3(0.f, 1.f, 0.f);
        const math::Vec3 helper = std::abs(axis.y) < 0.99f ? math::Vec3(0.f, 1.f, 0.f) : math::Vec3(1.f, 0.f, 0.f);
        const math::Vec3 right = math::Normalized(math::Cross(helper, axis));
        const math::Vec3 up = math::Cross(axis, right);

        const float minCos = std::cos(math::Radians(std::clamp(angleDegrees, 0.f, 180.f)));
        const float cosTheta = RandomRange(minCos, 1.f);
        const float sinTheta = std::sqrt(std::max(0.f, 1.f - cosTheta * cosTheta));
        const float phi = RandomRange(0.f, math::Radians(360.f));

        return axis * cosTheta + right * (sinTheta * std::cos(phi)) + up * (sinTheta * std::sin(phi));
    }

    static void SpawnParticle(const ParticleEmitter& emitter, EmitterState& state, const math::Mat4& world)
    {
        if (static_cast<int>(state.particles.size()) >= std::min(emitter.maxParticles, MaxParticlesPerEmitter))
        {
            return;
        }

        const math::Vec3 basisX(world[0]);
        const math::Vec3 basisY(world[1]);
        const math::Vec3 basisZ(world[2]);
        const float scale = math::Magnitude(basisX);
        const auto rotate = [&](const math::Vec3& local)
        {
            return basisX * local.x + basisY * local.y + basisZ * local.z;
        };

        const math::Vec3 spawnOffset = RandomDirectionInCone({ 0.f, 1.f, 0.f }, 180.f) * RandomRange(0.f, emitter.spawnRadius);

        Particle& particle = state.particles.emplace_back();
        particle.pos = math::Vec3(world[3]) + rotate(emitter.offset + spawnOffset);
        particle.velocity = rotate(RandomDirectionInCone(emitter.direction, emitter.spreadAngle))
            * RandomRange(emitter.speedMin, emitter.speedMax);
        particle.lifetime = std::max(0.01f, RandomRange(emitter.lifetimeMin, emitter.lifetimeMax));
        particle.sizeScale = scale * std::max(0.f, 1.f + RandomRange(-emitter.sizeVariance, emitter.sizeVariance));
        particle.rotation = RandomRange(0.f, 360.f);
        particle.spin = RandomRange(-emitter.maxSpin, emitter.maxSpin);
    }

    static void SimulateParticles(const ParticleEmitter& emitter, EmitterState& state, const float dt)
    {
        const float damping = std::max(0.f, 1.f - emitter.drag * dt);
        for (auto& particle : state.particles)
        {
            particle.age += dt;
            particle.velocity += emitter.gravity * dt;
            particle.velocity *= damping;
            particle.pos += particle.velocity * dt;
            particle.rotation += particle.spin * dt;
        }

        std::erase_if(state.particles, [](const Particle& particle) { return particle.age >= particle.lifetime; });
    }

    static bool SimulateEmitter(const ParticleEmitter& emitter, EmitterState& state, const math::Mat4& world, const float dt)
    {
        SimulateParticles(emitter, state, dt);

        state.time += dt;
        const float time = state.time - emitter.startDelay;
        const bool looping = emitter.looping && emitter.duration > 0.f;
        if (time >= 0.f)
        {
            if (looping)
            {
                const int cycle = static_cast<int>(time / emitter.duration);
                if (cycle != state.cycle)
                {
                    state.cycle = cycle;
                    state.burstSpawned = false;
                }
            }

            if (!state.burstSpawned)
            {
                for (int i = 0; i < emitter.burstCount; ++i)
                {
                    SpawnParticle(emitter, state, world);
                }
                state.burstSpawned = true;
            }

            if (looping || time < emitter.duration)
            {
                state.spawnAccumulator += std::max(0.f, emitter.spawnRate) * dt;
                while (state.spawnAccumulator >= 1.f)
                {
                    SpawnParticle(emitter, state, world);
                    state.spawnAccumulator -= 1.f;
                }
            }
        }

        return !looping && time >= emitter.duration && state.particles.empty();
    }

    ecs::SystemDeclaration ParticleUpdateSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("ParticleUpdateSystem")
                .WithComponent<const TransformComponent>()
                .WithComponent<components::ParticleSystemComponent>()
                .WithDependency<ecs::systems::RootTransformSystem>();
    }

    void ParticleUpdateSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ParticleUpdateSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* world = Application::Get()->GetWorld();
            const auto& entities = updateData.GetEntities();
            const auto* transforms = updateData.GetComponentArray<const TransformComponent>();
            auto* particleComps = updateData.GetComponentArray<components::ParticleSystemComponent>();
            const float frameTime = std::min(Application::Get()->GetDeltaTime(), MaxTimeStep);
#if SPARK_EDITOR
            auto* editor = Application::Get()->GetEditor();
            const bool gameRunning = editor->InGameMode();
#else
            constexpr bool gameRunning = true;
#endif

            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& component = particleComps[i];
                const auto& transform = transforms[i];
                if (!component.system.IsSet() || transform.worldTransform[3].x == std::numeric_limits<float>::max())
                {
                    continue;
                }

                const auto& system = component.system.GetAsset();
                if (!system)
                {
                    continue;
                }

                bool paused = component.paused;
#if SPARK_EDITOR
                if (*entities[i].scene != editor->GetModeManager().GetAssetScene())
                {
                    paused |= gameRunning && world->Paused();
                }
#else
                paused |= world->Paused();
#endif
                if (paused)
                {
                    continue;
                }

                component.emitters.resize(system->m_Emitters.size());
                bool finished = true;
                for (size_t emitter = 0; emitter < system->m_Emitters.size(); ++emitter)
                {
                    if (system->m_Emitters[emitter].enabled)
                    {
                        finished &= SimulateEmitter(system->m_Emitters[emitter], component.emitters[emitter], transform.worldTransform, frameTime);
                    }
                    else
                    {
                        component.emitters[emitter] = {};
                    }
                }
                component.finished = finished;

                if (finished && component.destroyOnFinish && gameRunning)
                {
                    world->DestroyEntity(entities[i]);
                }
            }
        });
    }
}
