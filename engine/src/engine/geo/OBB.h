#pragma once

#include "spark.h"
#include "engine/math/math.h"

namespace se::geo
{
    struct OBB
    {
        SPARK_POD_CLASS()

        SPARK_MEMBER(Serialized)
        math::Vec3 center = {};

        SPARK_MEMBER(Serialized)
        math::Vec3 extents = {}; // Half-size along each axis

        SPARK_MEMBER(Serialized)
        math::Vec3 axes[3] = { {1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f} };

        static OBB FromExtentsAndTransform(const math::Vec3& localExtents,
                                           const math::Mat4& transform,
                                           const math::Vec3& localCenter = {})
        {
            OBB obb;
            obb.center = math::Vec3(transform * math::Vec4(localCenter, 1.f));

            const math::Vec3 transformedAxes[3] = {
                math::Vec3(transform[0]),
                math::Vec3(transform[1]),
                math::Vec3(transform[2])
            };

            constexpr float epsilon = 1e-6f;
            const float lengthX = math::Magnitude(transformedAxes[0]);

            obb.axes[0] = lengthX > epsilon ? transformedAxes[0] / lengthX : math::Vec3(1.f, 0.f, 0.f);

            math::Vec3 axisY = transformedAxes[1] - obb.axes[0] * math::Dot(transformedAxes[1], obb.axes[0]);
            if (math::MagnitudeSquared(axisY) <= epsilon * epsilon)
            {
                const math::Vec3 fallback = std::abs(obb.axes[0].x) < 0.9f
                    ? math::Vec3(1.f, 0.f, 0.f)
                    : math::Vec3(0.f, 1.f, 0.f);
                axisY = fallback - obb.axes[0] * math::Dot(fallback, obb.axes[0]);
            }
            obb.axes[1] = math::Normalized(axisY);
            obb.axes[2] = math::Normalized(math::Cross(obb.axes[0], obb.axes[1]));
            if (math::Dot(obb.axes[2], transformedAxes[2]) < 0.f)
            {
                obb.axes[2] = -obb.axes[2];
            }

            const math::Vec3 localHalfAxes = {
                std::abs(localExtents.x),
                std::abs(localExtents.y),
                std::abs(localExtents.z)
            };
            for (size_t i = 0; i < 3; ++i)
            {
                obb.extents[i] = localHalfAxes.x * std::abs(math::Dot(transformedAxes[0], obb.axes[i]))
                    + localHalfAxes.y * std::abs(math::Dot(transformedAxes[1], obb.axes[i]))
                    + localHalfAxes.z * std::abs(math::Dot(transformedAxes[2], obb.axes[i]));
            }

            return obb;
        }

        bool operator==(const OBB& rhs) const
        {
            return center == rhs.center && extents == rhs.extents
                && axes[0] == rhs.axes[0] && axes[1] == rhs.axes[1] && axes[2] == rhs.axes[2];
        }
    };
}
