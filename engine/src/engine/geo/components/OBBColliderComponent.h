#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/ecs/Signal.h"
#include "engine/geo/CollisionChannel.h"
#include "engine/geo/singleton_components/CollisionComponent.h"

namespace se::geo::components
{
    struct OBBColliderComponent : ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        math::Vec3 center = {};

        SPARK_MEMBER(Serialized)
        math::Vec3 extents = {};

        SPARK_MEMBER(Serialized)
        bool dynamic = false;

        SPARK_MEMBER(Serialized)
        bool pushable = false;

        SPARK_MEMBER(Serialized)
        ecs::Signal<ecs::Id, ecs::Id> onCollisionEnter;

        SPARK_MEMBER(Serialized)
        CollisionChannel collisionChannel = string::Symbol("Default");
    };

}
