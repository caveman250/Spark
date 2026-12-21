#pragma once

#include "engine/reflect/Reflect.h"
#include "engine/math/math.h"

namespace se::render
{
    class FrameBuffer;

    struct DirLight
    {
        SPARK_POD_CLASS()

        SPARK_MEMBER(Serialized)
        math::Vec3 dir;

        SPARK_MEMBER(Serialized)
        math::Vec3 color;

        SPARK_MEMBER(Serialized)
        bool castShadow;

        std::shared_ptr<FrameBuffer> shadowMap = nullptr;
        size_t renderGroup = {};
        math::Mat4 view = {};
        math::Mat4 proj = {};
        math::Mat4 viewProj = {};
        float texelWorldSize = 0.f;
        float depthPerWorldUnit = 0.f;
    };
}
