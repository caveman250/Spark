#pragma once

#include "spark.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/Vec3.h"

namespace se::ecs
{
    class World;
}

namespace se::geo::singleton_components
{
    struct ColliderRecord;
}

namespace se::physics::components
{
    struct RigidBodyComponent;
}

namespace se::physics::util
{
    bool IsDynamic(const components::RigidBodyComponent& body);
    bool IsAsleep(const components::RigidBodyComponent& body);

    math::Vec3 GetInverseInertia(const components::RigidBodyComponent& body, const geo::singleton_components::ColliderRecord& collider);
    math::Vec3 ApplyInverseInertia(const math::Vec3& inverseInertia, const geo::singleton_components::ColliderRecord& collider, const math::Vec3& torque);

    // Must be called outside of systems, such as from a signal. A client predicts it, so the server must apply the same impulse.
    void ApplyImpulse(ecs::World& world, const ecs::Id& entity, const math::Vec3& impulse, const math::Vec3& position);
    void ApplyImpulseAtOffset(ecs::World& world, const ecs::Id& entity, const math::Vec3& impulse, const math::Vec3& offset);

    void CaptureKinematicPositions(ecs::World& world);
}
