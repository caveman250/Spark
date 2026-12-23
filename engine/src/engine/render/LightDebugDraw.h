#pragma once

#include "spark.h"
#include "engine/debug/Graphics.h"
#include "engine/render/LightTransform.h"

namespace se::render
{
    inline constexpr int LightDebugSegments = 32;

    // Arc of radius around center, from angle 'from' to angle 'to', in the plane spanned by the unit axes a and b.
    inline void DrawDebugArc(const math::Vec3& center, const math::Vec3& a, const math::Vec3& b, const float radius,
                             const float from, const float to, const math::Vec4& colour)
    {
        auto& graphics = debug::Graphics::Get();
        const auto point = [&](const int segment)
        {
            const float angle = from + (to - from) * static_cast<float>(segment) / LightDebugSegments;
            return center + a * (std::cos(angle) * radius) + b * (std::sin(angle) * radius);
        };
        for (int i = 0; i < LightDebugSegments; ++i)
        {
            graphics.AddLine(point(i), point(i + 1), colour);
        }
    }

    inline void DrawPointLightDebug(const math::Vec3& position, const float range)
    {
        const math::Vec4 colour(1.f, 0.9f, 0.2f, 1.f);
        const float fullCircle = math::Radians(360.f);
        const math::Vec3 x(1.f, 0.f, 0.f);
        const math::Vec3 y(0.f, 1.f, 0.f);
        const math::Vec3 z(0.f, 0.f, 1.f);
        DrawDebugArc(position, x, y, range, 0.f, fullCircle, colour);
        DrawDebugArc(position, x, z, range, 0.f, fullCircle, colour);
        DrawDebugArc(position, y, z, range, 0.f, fullCircle, colour);
    }

    inline void DrawSpotLightDebug(const LightTransform& frame, const float range, const float innerAngle, const float outerAngle)
    {
        auto& graphics = debug::Graphics::Get();
        const float fullCircle = math::Radians(360.f);

        const auto drawCone = [&](const float angleDegrees, const math::Vec4& colour)
        {
            const float angle = math::Radians(angleDegrees);
            const math::Vec3 center = frame.pos + frame.forward * (range * std::cos(angle));
            const float radius = range * std::sin(angle);
            DrawDebugArc(center, frame.right, frame.up, radius, 0.f, fullCircle, colour);
            graphics.AddLine(frame.pos, center + frame.right * radius, colour);
            graphics.AddLine(frame.pos, center - frame.right * radius, colour);
            graphics.AddLine(frame.pos, center + frame.up * radius, colour);
            graphics.AddLine(frame.pos, center - frame.up * radius, colour);
        };

        const float outer = std::clamp(outerAngle, 1.f, 89.f);
        const float inner = std::clamp(innerAngle, 0.f, outer - 0.5f);
        const math::Vec4 outerColour(1.f, 0.9f, 0.2f, 1.f);
        drawCone(outer, outerColour);
        drawCone(inner, math::Vec4(1.f, 0.5f, 0.1f, 1.f));

        // End cap showing the reach of the light
        const float cap = math::Radians(outer);
        DrawDebugArc(frame.pos, frame.forward, frame.right, range, -cap, cap, outerColour);
        DrawDebugArc(frame.pos, frame.forward, frame.up, range, -cap, cap, outerColour);
    }

    inline void DrawRectLightDebug(const LightTransform& frame, const float range, const float width, const float height,
                                   const float barnDoorAngle, const float barnDoorLength)
    {
        auto& graphics = debug::Graphics::Get();
        const math::Vec4 rectColour(1.f, 0.9f, 0.2f, 1.f);
        const math::Vec4 rangeColour(1.f, 0.5f, 0.1f, 1.f);

        const math::Vec3 x = frame.right * (width * 0.5f);
        const math::Vec3 y = frame.up * (height * 0.5f);
        const math::Vec3 corners[4] = { frame.pos - x - y, frame.pos + x - y, frame.pos + x + y, frame.pos - x + y };
        for (int i = 0; i < 4; ++i)
        {
            graphics.AddLine(corners[i], corners[(i + 1) % 4], rectColour);
            // Emission direction
            graphics.AddLine(corners[i], corners[i] + frame.forward, rectColour);
        }
        graphics.AddLine(corners[0], corners[2], rectColour);
        graphics.AddLine(corners[1], corners[3], rectColour);

        const float doorAngle = math::Radians(std::clamp(barnDoorAngle, 0.f, 90.f));
        const float doorLength = std::max(barnDoorLength, 0.f);
        const math::Vec3 depth = frame.forward * (doorLength * std::cos(doorAngle));
        const float spread = doorLength * std::sin(doorAngle);
        const math::Vec3 outward[4] = { frame.up * -spread, frame.right * spread, frame.up * spread, frame.right * -spread };
        const math::Vec4 doorColour(0.3f, 0.8f, 1.f, 1.f);
        for (int i = 0; i < 4; ++i)
        {
            const math::Vec3& a = corners[i];
            const math::Vec3& b = corners[(i + 1) % 4];
            const math::Vec3 tip = depth + outward[i];
            graphics.AddLine(a, a + tip, doorColour);
            graphics.AddLine(b, b + tip, doorColour);
            graphics.AddLine(a + tip, b + tip, doorColour);
        }

        // The light reaches a hemisphere in front of the rect
        const float quarter = math::Radians(90.f);
        DrawDebugArc(frame.pos, frame.forward, frame.right, range, -quarter, quarter, rangeColour);
        DrawDebugArc(frame.pos, frame.forward, frame.up, range, -quarter, quarter, rangeColour);
        DrawDebugArc(frame.pos, frame.right, frame.up, range, 0.f, math::Radians(360.f), rangeColour);
    }
}
