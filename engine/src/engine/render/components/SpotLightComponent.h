#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/ecs/Component.h"
#include "engine/render/ResourceHandle.h"
#include "engine/render/MaterialInstance.h"

namespace se::render::components
{
    struct SpotLightComponent : ecs::Component
    {
        SPARK_COMPONENT()

        SpotLightComponent() = default;
        SpotLightComponent(const SpotLightComponent& other)
            : color(other.color)
            , power(other.power)
            , range(other.range)
            , innerAngle(other.innerAngle)
            , outerAngle(other.outerAngle)
            , castShadow(other.castShadow)
        {
        }

        SpotLightComponent& operator=(const SpotLightComponent& other)
        {
            if (this != &other)
            {
                color = other.color;
                power = other.power;
                range = other.range;
                innerAngle = other.innerAngle;
                outerAngle = other.outerAngle;
                castShadow = other.castShadow;
                shadowMap = {};
                shadowMapOwner = 0;
#if SPARK_EDITOR
                iconMaterial.reset();
                vertBuffer.Reset();
                indexBuffer.Reset();
#endif
            }
            return *this;
        }

        SPARK_MEMBER(Serialized)
        math::Vec3 color = { 1.f };

        SPARK_MEMBER(Serialized)
        float power = 25.f;

        SPARK_MEMBER(Serialized)
        float range = 20.f;

        SPARK_MEMBER(Serialized)
        float innerAngle = 20.f;

        SPARK_MEMBER(Serialized)
        float outerAngle = 30.f;

        SPARK_MEMBER(Serialized)
        bool castShadow = false;

        FrameBufferHandle shadowMap = {};
        uint64_t shadowMapOwner = 0;

#if SPARK_EDITOR
        std::shared_ptr<MaterialInstance> iconMaterial = {};
        VertexBufferHandle vertBuffer = {};
        IndexBufferHandle indexBuffer = {};
#endif
    };
}
