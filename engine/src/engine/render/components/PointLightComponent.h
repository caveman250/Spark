#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/ecs/Component.h"
#include "engine/render/ResourceHandle.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/PointLightShadow.h"

#include <array>

namespace se::render::components
{
    struct PointLightComponent : ecs::Component
    {
        SPARK_COMPONENT()

        PointLightComponent() = default;
        PointLightComponent(const PointLightComponent& other)
            : color(other.color)
            , power(other.power)
            , castShadow(other.castShadow)
            , shadowDistance(other.shadowDistance)
        {
        }

        PointLightComponent& operator=(const PointLightComponent& other)
        {
            if (this != &other)
            {
                color = other.color;
                power = other.power;
                castShadow = other.castShadow;
                shadowDistance = other.shadowDistance;
                shadowMap.reset();
                shadowFaceFrameBuffers = {};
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
        float power = 5.f;

        SPARK_MEMBER(Serialized)
        bool castShadow = false;

        SPARK_MEMBER(Serialized)
        float shadowDistance = 50.f;

        std::shared_ptr<asset::Texture> shadowMap = nullptr;
        std::array<FrameBufferHandle, PointLightShadowFaceCount> shadowFaceFrameBuffers = {};
        uint64_t shadowMapOwner = 0;

#if SPARK_EDITOR
        std::shared_ptr<MaterialInstance> iconMaterial = {};
        VertexBufferHandle vertBuffer = {};
        IndexBufferHandle indexBuffer = {};
#endif
    };
}
