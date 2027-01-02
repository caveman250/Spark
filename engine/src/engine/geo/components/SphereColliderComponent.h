#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/ecs/Signal.h"
#include "engine/geo/CollisionChannel.h"

namespace se::geo::components
{
    struct SphereColliderComponent : ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        math::Vec3 center = {};

        SPARK_MEMBER(Serialized)
        float radius = 0.5f;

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
