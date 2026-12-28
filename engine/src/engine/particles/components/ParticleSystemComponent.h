#pragma once

#include "spark.h"
#include "engine/asset/AssetReference.h"
#include "engine/ecs/Component.h"
#include "engine/math/math.h"
#include "engine/particles/ParticleSystem.h"

namespace se::particles
{
    struct Particle
    {
        math::Vec3 pos = {};
        math::Vec3 velocity = {};
        float age = 0.f;
        float lifetime = 1.f;
        float sizeScale = 1.f;
        float rotation = 0.f;
        float spin = 0.f;
    };

    struct EmitterState
    {
        float time = 0.f;
        float spawnAccumulator = 0.f;
        int cycle = 0;
        bool burstSpawned = false;
        std::vector<Particle> particles = {};
    };
}

namespace se::particles::components
{
    struct ParticleSystemComponent : ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        asset::AssetReference<ParticleSystem> system = {};

        SPARK_MEMBER(Serialized)
        bool destroyOnFinish = false;

        std::vector<EmitterState> emitters = {};
        bool paused = false;
        bool finished = false;
    };
}
