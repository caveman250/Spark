#pragma once

#include "engine/ecs/components/TransformComponent.h"
#include "engine/render/DirLight.h"
#include "engine/render/PointLight.h"
#include "engine/render/RectLight.h"
#include "engine/render/SpotLight.h"
#include "engine/render/components/DirLightComponent.h"
#include "engine/render/components/PointLightComponent.h"
#include "engine/render/components/RectLightComponent.h"
#include "engine/render/components/SpotLightComponent.h"

namespace se::render::util
{
    inline constexpr int DirLightShadowSize = 1024;

    DirLight CreateDirLight(const components::DirLightComponent& component, const ecs::components::TransformComponent& transform);
    PointLight CreatePointLight(const components::PointLightComponent& component, const ecs::components::TransformComponent& transform);
    void SetPointLightShadowViews(PointLight& light, bool flipY);
    SpotLight CreateSpotLight(const components::SpotLightComponent& component, const ecs::components::TransformComponent& transform);
    RectLight CreateRectLight(const components::RectLightComponent& component, const ecs::components::TransformComponent& transform);
}
