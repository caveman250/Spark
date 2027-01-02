#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/math/Vec3.h"

namespace se::physics::components
{
    SPARK_ENUM()
    enum class RigidBodyType
    {
        Dynamic,
        Kinematic
    };

    struct RigidBodyComponent : ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        RigidBodyType type = RigidBodyType::Dynamic;

        SPARK_MEMBER(Serialized)
        float mass = 1.f;

        SPARK_MEMBER(Serialized)
        float friction = 0.5f;

        SPARK_MEMBER(Serialized)
        float restitution = 0.f;

        SPARK_MEMBER(Serialized)
        float linearDamping = 0.05f;

        SPARK_MEMBER(Serialized)
        float angularDamping = 0.5f;

        SPARK_MEMBER(Serialized)
        float gravityScale = 1.f;

        SPARK_MEMBER(Serialized)
        bool freezeRotation = false;

        SPARK_MEMBER(Serialized, Replicated, Predicted)
        math::Vec3 linearVelocity = {};

        // Radians per second.
        SPARK_MEMBER(Serialized, Replicated, Predicted)
        math::Vec3 angularVelocity = {};

        SPARK_MEMBER(Replicated, Predicted)
        float sleepTime = 0.f;
    };
}
