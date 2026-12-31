#pragma once

#include "spark.h"
#include "engine/asset/mesh/StaticMesh.h"
#include "engine/math/math.h"
#include "engine/render/IndexRange.h"

namespace se::render
{
    class MaterialInstance;
}

namespace se::particles
{
    struct EmitterState;
    struct Particle;
    struct ParticleEmitter;
}

namespace se::particles::components
{
    struct ParticleSystemComponent;
}

namespace se::particles::util
{
    struct ParticleRef
    {
        const ParticleEmitter* emitter = nullptr;
        const Particle* particle = nullptr;
    };

    struct ParticleRun
    {
        const ParticleEmitter* emitter = nullptr;
        render::IndexRange range = {};
    };

    struct ParticleBatch
    {
        asset::StaticMesh mesh = {};
        std::vector<ParticleRun> runs = {};
        math::Vec3 centre = {};
    };

    void Restart(components::ParticleSystemComponent& component);

    ecs::Id SpawnParticleSystem(const ecs::Id& scene,
                                const std::string& path,
                                const math::Vec3& pos,
                                const math::Vec3& forward = math::Vec3(0.f, 0.f, 1.f),
                                bool replicated = false);

    bool SimulateEmitter(const ParticleEmitter& emitter, EmitterState& state, const math::Mat4& world, float dt);

    std::string GetTexturePath(const ParticleEmitter& emitter);
    std::shared_ptr<render::MaterialInstance> CreateParticleMaterial(const std::string& texturePath);
    ParticleBatch BuildParticleBatch(const std::vector<ParticleRef>& particles, const math::Mat4& view);
}
