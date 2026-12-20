#pragma once

#include "engine/math/math.h"

namespace se::ecs::components
{
    struct TransformComponent;
}

namespace se::ecs::util
{
    math::Mat4 BuildLocalTransform(const ecs::components::TransformComponent& transform);
    math::Mat4 BuildWorldTransform(const ecs::components::TransformComponent& transform);
    math::Vec3 BuildWorldPosition(const ecs::components::TransformComponent& transform, const math::Mat4& parentWorldTransform);
}
