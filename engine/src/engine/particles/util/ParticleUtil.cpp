#include "ParticleUtil.h"

#include "engine/Application.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/particles/components/ParticleSystemComponent.h"
#include "engine/render/MaterialInstance.h"

#include <random>

namespace se::particles::util
{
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

    bool SimulateEmitter(const ParticleEmitter& emitter, EmitterState& state, const math::Mat4& world, const float dt)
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

    std::string GetTexturePath(const ParticleEmitter& emitter)
    {
        return emitter.texture.IsSet()
            ? emitter.texture.GetAssetPath()
            : "/engine_assets/textures/particle_soft.sass";
    }

    std::shared_ptr<render::MaterialInstance> CreateParticleMaterial(const std::string& texturePath)
    {
        const asset::AssetReference<render::Material> materialAsset = "/engine_assets/materials/M_Particle.sass";
        auto material = std::make_shared<render::MaterialInstance>(materialAsset);
        const asset::AssetReference<asset::Texture> texture = texturePath;
        material->SetUniform("Texture", 1, &texture);
        return material;
    }

    ParticleBatch BuildParticleBatch(const std::vector<ParticleRef>& particles, const math::Mat4& view)
    {
        const math::Vec3 cameraRight(view[0].x, view[1].x, view[2].x);
        const math::Vec3 cameraUp(view[0].y, view[1].y, view[2].y);
        const math::Vec3 cameraBack(view[0].z, view[1].z, view[2].z);

        std::vector<std::pair<float, ParticleRef>> sorted;
        sorted.reserve(particles.size());
        ParticleBatch batch = {};
        for (const auto& ref : particles)
        {
            sorted.emplace_back(math::Dot(ref.particle->pos, cameraBack), ref);
            batch.centre += ref.particle->pos;
        }
        batch.centre /= static_cast<float>(std::max<size_t>(particles.size(), 1));
        std::ranges::stable_sort(sorted, {}, &std::pair<float, ParticleRef>::first);

        auto& mesh = batch.mesh;
        mesh.vertices.reserve(particles.size() * 4);
        mesh.uvs.reserve(particles.size() * 4);
        mesh.colours.reserve(particles.size() * 4);
        mesh.indices.reserve(particles.size() * 6);

        for (const auto& [emitter, particle] : sorted | std::views::values)
        {
            const float t = std::clamp(particle->age / particle->lifetime, 0.f, 1.f);
            const float halfSize = 0.5f * particle->sizeScale * std::lerp(emitter->startSize, emitter->endSize, t);
            const float alpha = std::lerp(emitter->startAlpha, emitter->endAlpha, t);
            const math::Vec3 colour = (emitter->startColour + (emitter->endColour - emitter->startColour) * t) * alpha;
            const math::Vec4 vertexColour(colour.x, colour.y, colour.z, emitter->blend == ParticleBlend::Additive ? 0.f : alpha);

            const float angle = math::Radians(particle->rotation);
            const math::Vec3 right = (cameraRight * std::cos(angle) + cameraUp * std::sin(angle)) * halfSize;
            const math::Vec3 up = (cameraUp * std::cos(angle) - cameraRight * std::sin(angle)) * halfSize;

            const auto first = static_cast<uint32_t>(mesh.vertices.size());
            const auto firstIndex = static_cast<uint32_t>(mesh.indices.size());
            mesh.vertices.insert(mesh.vertices.end(), {
                particle->pos - right - up,
                particle->pos + right - up,
                particle->pos + right + up,
                particle->pos - right + up });
            mesh.uvs.insert(mesh.uvs.end(), { math::Vec2(0.f, 0.f), math::Vec2(1.f, 0.f), math::Vec2(1.f, 1.f), math::Vec2(0.f, 1.f) });
            mesh.colours.insert(mesh.colours.end(), 4, vertexColour);
            mesh.indices.insert(mesh.indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });

            if (batch.runs.empty() || (batch.runs.back().emitter != emitter &&
                GetTexturePath(*batch.runs.back().emitter) != GetTexturePath(*emitter)))
            {
                batch.runs.push_back({ .emitter = emitter, .range = { .first = firstIndex } });
            }
            batch.runs.back().range.count += 6;
        }

        return batch;
    }

    void Restart(components::ParticleSystemComponent& component)
    {
        component.emitters.clear();
        component.finished = false;
    }

    ecs::Id SpawnParticleSystem(const ecs::Id& scene,
                                const std::string& path,
                                const math::Vec3& pos,
                                const math::Vec3& forward,
                                const bool replicated)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(scene, "Particle Effect");

        auto* transform = world->AddComponent<ecs::components::TransformComponent>(entity);
        transform->pos = pos;
        transform->rot.y = math::DirToYawDegrees(forward);

        auto* component = world->AddComponent<components::ParticleSystemComponent>(entity);
        component->system = path;
        component->destroyOnFinish = true;

        if (replicated)
        {
            bits::SetFlag(*entity.flags, ecs::IdFlags::Replicated);
        }

        return entity;
    }
}
