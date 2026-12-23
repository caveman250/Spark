#pragma once

#include "engine/math/math.h"
#include "ResourceHandle.h"

namespace se::render
{
    inline constexpr int SpotLightShadowSize = 1024;
    inline constexpr float SpotLightShadowNearPlane = 0.1f;

    struct SpotLight
    {
        math::Vec3 pos;
        math::Vec3 dir;
        math::Vec3 color;
        float power = 0.f;
        float range = 0.f;
        float cosInner = 1.f;
        float cosOuter = 0.f;
        bool castShadow = false;

        FrameBufferHandle shadowMap = {};
        size_t renderGroup = 0;
        math::Mat4 viewProj = {};
        // x: world size of a shadow texel at unit depth, y: near plane, z: far plane
        math::Vec3 shadowParams = {};
    };
}
