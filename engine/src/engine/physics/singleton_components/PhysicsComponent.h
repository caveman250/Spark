#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/math/Vec3.h"

namespace se::physics::singleton_components
{
    struct PhysicsComponent : ecs::Component
    {
        SPARK_SINGLETON_COMPONENT()

        std::unordered_map<uint64_t, math::Vec3> kinematicPositions = {};
    };
}
