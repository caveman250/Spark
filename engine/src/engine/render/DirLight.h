#pragma once

#include "engine/reflect/Reflect.h"
#include "engine/math/math.h"
#include "ResourceHandle.h"

namespace se::render
{
    struct DirLight
    {
        SPARK_POD_CLASS()

        SPARK_MEMBER(Serialized)
        math::Vec3 dir;

        SPARK_MEMBER(Serialized)
        math::Vec3 color;

        SPARK_MEMBER(Serialized)
        bool castShadow;

        FrameBufferHandle shadowMap = {};
        size_t renderGroup = {};
        math::Mat4 view = {};
        math::Mat4 proj = {};
        math::Mat4 viewProj = {};
        float texelWorldSize = 0.f;
        float depthPerWorldUnit = 0.f;
    };
}
