#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/geo/OBB.h"

namespace se::geo::singleton_components
{
    struct ColliderRecord
    {
        bool dynamic = false;
        OBB obb = {};
        math::Vec3 pos = {};
        math::Mat4 worldTransform = {};
        math::Mat4 parentWorldTransform = {};
        string::Symbol channel = {};
        std::vector<ecs::Id> collisions = {};
    };

    struct CollisionComponent : ecs::Component
    {
        SPARK_SINGLETON_COMPONENT()

        std::map<ecs::Id, ColliderRecord> colliders = {};
        std::mutex mutex = {};
    };
}
