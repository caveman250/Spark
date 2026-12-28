#pragma once

#include "spark.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/texture/Texture.h"
#include "engine/math/math.h"
#include "engine/reflect/Object.h"

namespace se::particles
{
    SPARK_ENUM()
    enum class ParticleBlend
    {
        Alpha,
        Additive
    };

    struct ParticleEmitter : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::string name = "Emitter";

        SPARK_MEMBER(Serialized)
        bool enabled = true;

        SPARK_MEMBER(Serialized)
        bool looping = true;

        SPARK_MEMBER(Serialized)
        float startDelay = 0.f;

        SPARK_MEMBER(Serialized)
        float duration = 1.f;

        SPARK_MEMBER(Serialized)
        float spawnRate = 20.f;

        SPARK_MEMBER(Serialized)
        int burstCount = 0;

        SPARK_MEMBER(Serialized)
        int maxParticles = 256;

        SPARK_MEMBER(Serialized)
        float lifetimeMin = 0.8f;

        SPARK_MEMBER(Serialized)
        float lifetimeMax = 1.2f;

        SPARK_MEMBER(Serialized)
        math::Vec3 offset = {};

        SPARK_MEMBER(Serialized)
        float spawnRadius = 0.1f;

        SPARK_MEMBER(Serialized)
        math::Vec3 direction = math::Vec3(0.f, 1.f, 0.f);

        SPARK_MEMBER(Serialized)
        float spreadAngle = 20.f;

        SPARK_MEMBER(Serialized)
        float speedMin = 1.f;

        SPARK_MEMBER(Serialized)
        float speedMax = 2.f;

        SPARK_MEMBER(Serialized)
        math::Vec3 gravity = {};

        SPARK_MEMBER(Serialized)
        float drag = 0.f;

        SPARK_MEMBER(Serialized)
        float startSize = 0.4f;

        SPARK_MEMBER(Serialized)
        float endSize = 0.8f;

        SPARK_MEMBER(Serialized)
        float sizeVariance = 0.2f;

        SPARK_MEMBER(Serialized)
        math::Vec3 startColour = math::Vec3(1.f, 1.f, 1.f);

        SPARK_MEMBER(Serialized)
        math::Vec3 endColour = math::Vec3(1.f, 1.f, 1.f);

        SPARK_MEMBER(Serialized)
        float startAlpha = 1.f;

        SPARK_MEMBER(Serialized)
        float endAlpha = 0.f;

        SPARK_MEMBER(Serialized)
        float maxSpin = 45.f;

        SPARK_MEMBER(Serialized)
        ParticleBlend blend = ParticleBlend::Alpha;

        SPARK_MEMBER(Serialized)
        asset::AssetReference<asset::Texture> texture = "/engine_assets/textures/particle_soft.sass";
    };
}
