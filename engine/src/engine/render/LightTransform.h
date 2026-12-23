#pragma once

#include "engine/math/math.h"

namespace se::render
{
    // Unscaled world space frame of a light. Lights emit along forward (+Z).
    struct LightTransform
    {
        math::Vec3 pos;
        math::Vec3 right;
        math::Vec3 up;
        math::Vec3 forward;
    };

    inline LightTransform GetLightTransform(const math::Mat4& world)
    {
        const auto column = [&world](const size_t i) { return math::Vec3(world[i][0], world[i][1], world[i][2]); };
        return { column(3), math::Normalized(column(0)), math::Normalized(column(1)), math::Normalized(column(2)) };
    }

    inline math::Mat4 GetLightView(const math::Vec3& eye, const math::Vec3& forward)
    {
        const math::Vec3 up = (std::abs(forward.y) > 0.99f) ? math::Vec3(0.f, 0.f, 1.f) : math::Vec3(0.f, 1.f, 0.f);
        return math::LookAt(eye, eye + forward, up);
    }
}
