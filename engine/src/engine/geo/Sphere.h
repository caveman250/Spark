#pragma once

#include "spark.h"
#include "engine/math/math.h"

namespace se::geo
{
    struct Sphere
    {
        math::Vec3 center = {};
        float radius = 0.f;

        static Sphere FromRadiusAndTransform(const float localRadius,
                                             const math::Mat4& transform,
                                             const math::Vec3& localCenter = {})
        {
            const float scale = std::max({ math::Magnitude(math::Vec3(transform[0])),
                                           math::Magnitude(math::Vec3(transform[1])),
                                           math::Magnitude(math::Vec3(transform[2])) });
            return { math::Vec3(transform * math::Vec4(localCenter, 1.f)), std::abs(localRadius) * scale };
        }
    };
}
