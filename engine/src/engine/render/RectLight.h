#pragma once

#include "engine/math/math.h"
#include "ResourceHandle.h"

namespace se::render
{
    inline constexpr int RectLightShadowSize = 1024;

    struct RectLight
    {
        math::Vec3 pos;
        math::Vec3 dir;
        math::Vec3 right;
        math::Vec3 up;
        math::Vec3 color;
        float power = 0.f;
        float range = 0.f;
        float halfWidth = 0.f;
        float halfHeight = 0.f;
        // x: how far the barn door tips sit in front of the rect, y: how far they spread beyond its edges
        math::Vec3 barnDoor = {};
        bool castShadow = false;

        FrameBufferHandle shadowMap = {};
        size_t renderGroup = 0;
        math::Mat4 viewProj = {};
        // x: world size of a shadow texel at unit depth, y: near plane, z: far plane
        math::Vec3 shadowParams = {};
    };
}
