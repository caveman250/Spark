#pragma once

#include "engine/reflect/Reflect.h"
#include "engine/math/math.h"
#include "PointLightShadow.h"

#include <array>

namespace se::asset
{
    class Texture;
}

namespace se::render
{
    class FrameBuffer;

    struct PointLight
    {
        SPARK_POD_CLASS()

        SPARK_MEMBER(Serialized)
        math::Vec3 pos;

        SPARK_MEMBER(Serialized)
        math::Vec3 color;

        SPARK_MEMBER(Serialized)
        float power;

        SPARK_MEMBER(Serialized)
        bool castShadow = false;

        float shadowDistance = 50.f;
        std::shared_ptr<asset::Texture> shadowMap = nullptr;
        std::array<size_t, PointLightShadowFaceCount> renderGroups = {};
        std::array<math::Mat4, PointLightShadowFaceCount> viewProj = {};
    };
}
