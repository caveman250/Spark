#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/ecs/Component.h"
#include "engine/render/ResourceHandle.h"
#include "engine/render/MaterialInstance.h"

namespace se::render::components
{
    struct RectLightComponent : ecs::Component
    {
        SPARK_COMPONENT()

        RectLightComponent() = default;
        RectLightComponent(const RectLightComponent& other)
            : color(other.color)
            , power(other.power)
            , range(other.range)
            , width(other.width)
            , height(other.height)
            , barnDoorAngle(other.barnDoorAngle)
            , barnDoorLength(other.barnDoorLength)
            , castShadow(other.castShadow)
        {
        }

        RectLightComponent& operator=(const RectLightComponent& other)
        {
            if (this != &other)
            {
                color = other.color;
                power = other.power;
                range = other.range;
                width = other.width;
                height = other.height;
                barnDoorAngle = other.barnDoorAngle;
                barnDoorLength = other.barnDoorLength;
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
        float width = 2.f;

        SPARK_MEMBER(Serialized)
        float height = 1.f;

        // Degrees from the emission direction: 0 closes the doors to a straight tunnel, 90 opens them flat
        SPARK_MEMBER(Serialized)
        float barnDoorAngle = 90.f;

        SPARK_MEMBER(Serialized)
        float barnDoorLength = 0.5f;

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
