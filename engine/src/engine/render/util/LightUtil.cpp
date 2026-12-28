#include "LightUtil.h"

#include "engine/render/LightTransform.h"
#include "engine/render/PointLightShadow.h"

namespace se::render::util
{
    DirLight CreateDirLight(const components::DirLightComponent& component, const ecs::components::TransformComponent& transform)
    {
        const math::Vec3 forward(transform.transform[2][0], transform.transform[2][1], transform.transform[2][2]);

        const math::Vec3 lightDir = math::Normalized(forward); // (-0.42, -0.64, 0.64)
        const math::Vec3 target = math::Vec3(0.f, 0.f, 0.f);        // or camera->pos
        const math::Vec3 lightPos = target - lightDir * 50.f;
        const math::Vec3 up = (std::abs(lightDir.y) > 0.99f)
            ? math::Vec3(0.f, 0.f, 1.f)
            : math::Vec3(0.f, 1.f, 0.f);

        const math::Mat4 lightView = math::LookAt(lightPos, target, up);

        // Build orthographic projection matrix for the directional light
        constexpr float halfSize = 40.0f;
        constexpr float nearPlane = 1.0f;
        constexpr float farPlane = 150.0f;
        const math::Mat4 lightProj = math::Ortho(-halfSize, halfSize, -halfSize, halfSize, nearPlane, farPlane);

        const math::Mat4 lightViewProj = lightProj * lightView;

        return DirLight{ lightDir, component.color, component.castShadow, {}, 0, lightView, lightProj, lightViewProj,
                         (2.f * halfSize) / static_cast<float>(DirLightShadowSize), 1.f / (farPlane - nearPlane) };
    }

    PointLight CreatePointLight(const components::PointLightComponent& component, const ecs::components::TransformComponent& transform)
    {
        PointLight light;
        light.pos = transform.pos;
        light.color = component.color;
        light.power = component.power;
        light.castShadow = component.castShadow;
        light.range = std::max(component.range, PointLightShadowNearPlane + 0.01f);
        return light;
    }

    void SetPointLightShadowViews(PointLight& light, const bool flipY)
    {
        const math::Mat4 lightProj = math::Perspective(
            math::Radians(90.f), 1.f, PointLightShadowNearPlane, light.range);
        const math::Mat4 shadowProjection = GetPointLightShadowProjection(lightProj, flipY);
        for (size_t faceIndex = 0; faceIndex < PointLightShadowFaceCount; ++faceIndex)
        {
            const math::Vec3 direction = GetPointLightShadowFaceDirection(faceIndex);
            const math::Mat4 lightView = math::LookAt(
                light.pos, light.pos + direction, GetPointLightShadowFaceUp(faceIndex));
            light.viewProj[faceIndex] = shadowProjection * lightView;
        }
    }

    SpotLight CreateSpotLight(const components::SpotLightComponent& component, const ecs::components::TransformComponent& transform)
    {
        const auto frame = GetLightTransform(transform.worldTransform);

        // Keep the cone a valid perspective frustum, with a non-empty falloff between the two angles
        const float outerAngle = std::clamp(component.outerAngle, 1.f, 89.f);
        const float innerAngle = std::clamp(component.innerAngle, 0.f, outerAngle - 0.5f);

        SpotLight light;
        light.pos = frame.pos;
        light.dir = frame.forward;
        light.color = component.color;
        light.power = component.power;
        light.range = std::max(component.range, SpotLightShadowNearPlane + 0.01f);
        light.cosInner = std::cos(math::Radians(innerAngle));
        light.cosOuter = std::cos(math::Radians(outerAngle));
        light.castShadow = component.castShadow;

        const float fov = math::Radians(outerAngle * 2.f);
        light.viewProj = math::Perspective(fov, 1.f, SpotLightShadowNearPlane, light.range) * GetLightView(frame.pos, frame.forward);
        light.shadowParams = { 2.f * std::tan(fov * 0.5f) / SpotLightShadowSize, SpotLightShadowNearPlane, light.range };
        return light;
    }

    RectLight CreateRectLight(const components::RectLightComponent& component, const ecs::components::TransformComponent& transform)
    {
        const auto frame = GetLightTransform(transform.worldTransform);

        RectLight light;
        light.pos = frame.pos;
        light.dir = frame.forward;
        light.right = frame.right;
        light.up = frame.up;
        light.color = component.color;
        light.power = component.power;
        light.range = std::max(component.range, 0.1f);
        light.halfWidth = std::max(component.width, 0.01f) * 0.5f;
        light.halfHeight = std::max(component.height, 0.01f) * 0.5f;
        light.castShadow = component.castShadow;

        const float doorAngle = math::Radians(std::clamp(component.barnDoorAngle, 0.f, 90.f));
        const float doorLength = std::max(component.barnDoorLength, 0.f);
        light.barnDoor = { std::max(doorLength * std::cos(doorAngle), 0.0001f), doorLength * std::sin(doorAngle), 0.f };

        // A single shadow map approximates the area light: it looks out from behind the rect so that its
        // wide frustum covers the whole emitter, and starts its near plane just in front of the rect.
        const float fov = math::Radians(120.f);
        const float pullback = std::max(light.halfWidth, light.halfHeight) / std::tan(fov * 0.5f);
        const float nearPlane = pullback + 0.05f;
        const float farPlane = pullback + light.range;
        light.viewProj = math::Perspective(fov, 1.f, nearPlane, farPlane) * GetLightView(frame.pos - frame.forward * pullback, frame.forward);
        light.shadowParams = { 2.f * std::tan(fov * 0.5f) / RectLightShadowSize, nearPlane, farPlane };
        return light;
    }
}
