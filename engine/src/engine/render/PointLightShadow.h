#pragma once

#include "engine/math/Mat4.h"
#include "engine/math/Vec3.h"

namespace se::render
{
    inline constexpr size_t PointLightShadowFaceCount = 6;
    inline constexpr int PointLightShadowFaceSize = 512;
    inline constexpr float PointLightShadowNearPlane = 0.1f;

    inline math::Mat4 GetPointLightShadowProjection(const math::Mat4& projection, const bool flipY)
    {
        return flipY ? math::Scale(math::Vec3(1.f, -1.f, 1.f)) * projection : projection;
    }

    constexpr size_t GetPointLightShadowFaceIndex(const math::Vec3& direction)
    {
        const float absX = direction.x < 0.f ? -direction.x : direction.x;
        const float absY = direction.y < 0.f ? -direction.y : direction.y;
        const float absZ = direction.z < 0.f ? -direction.z : direction.z;

        if (absX >= absY && absX >= absZ)
        {
            return direction.x >= 0.f ? 0 : 1;
        }
        if (absY >= absZ)
        {
            return direction.y >= 0.f ? 2 : 3;
        }
        return direction.z >= 0.f ? 4 : 5;
    }

    constexpr bool IsPointLightShadowDistanceInRange(const float distance, const float shadowDistance)
    {
        return distance >= PointLightShadowNearPlane && distance <= shadowDistance;
    }

    constexpr float GetPointLightShadowProjectedDepth(const float faceDistance, const float shadowDistance)
    {
        return shadowDistance / (shadowDistance - PointLightShadowNearPlane)
            * (1.f - PointLightShadowNearPlane / faceDistance);
    }

    inline math::Vec3 GetPointLightShadowFaceDirection(const size_t faceIndex)
    {
        switch (faceIndex)
        {
        case 0: return { 1.f, 0.f, 0.f };
        case 1: return { -1.f, 0.f, 0.f };
        case 2: return { 0.f, 1.f, 0.f };
        case 3: return { 0.f, -1.f, 0.f };
        case 4: return { 0.f, 0.f, 1.f };
        default: return { 0.f, 0.f, -1.f };
        }
    }

    inline math::Vec3 GetPointLightShadowFaceUp(const size_t faceIndex)
    {
        switch (faceIndex)
        {
        case 2: return { 0.f, 0.f, 1.f };
        case 3: return { 0.f, 0.f, -1.f };
        default: return { 0.f, -1.f, 0.f };
        }
    }
}