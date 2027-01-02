#pragma once

#include "spark.h"
#include "engine/geo/Plane.h"
#include "engine/geo/Ray.h"
#include "engine/geo/OBB.h"
#include "engine/geo/Sphere.h"

namespace se::ecs
{
    class SystemUpdateData;
}

namespace se::ecs::components
{
    struct TransformComponent;
}

namespace se::geo::singleton_components
{
    struct CollisionComponent;
    struct ColliderPair;
    struct ColliderRecord;
}

namespace se::net::singleton_components
{
    struct NetworkSessionComponent;
}

namespace se::geo::util
{
    struct RayCastHit
    {
        math::Vec3 intersectionPoint = {};
    };

    struct PenetrationInfo
    {
        math::Vec3 axis;
        float depth;
    };

    struct ContactPoint
    {
        math::Vec3 position = {};
        float depth = 0.f;
    };

    struct ContactManifold
    {
        math::Vec3 normal = {};
        std::array<ContactPoint, 4> points = {};
        size_t count = 0;
    };

    std::optional<PenetrationInfo> GetMinimumPenetrationAxis(const OBB& a, const OBB& b);

    std::optional<ContactManifold> GetContactManifold(const singleton_components::ColliderRecord& a,
                                                      const singleton_components::ColliderRecord& b,
                                                      float margin);

    void AddCollider(singleton_components::CollisionComponent& collision,
                     const net::singleton_components::NetworkSessionComponent* session,
                     const ecs::SystemUpdateData& updateData,
                     const ecs::Id& entity,
                     const ecs::components::TransformComponent& transform,
                     bool pushable,
                     singleton_components::ColliderRecord record);
    void MoveCollider(singleton_components::ColliderRecord& record, const math::Vec3& worldDelta);
    void FindColliderPairs(singleton_components::CollisionComponent& collision);
    void AddCollision(singleton_components::CollisionComponent& collision, const singleton_components::ColliderPair& pair);

    bool IsPhysicsPair(const singleton_components::ColliderRecord& a, const singleton_components::ColliderRecord& b);

    bool ResolveCollisionPair(singleton_components::ColliderRecord& a,
                              singleton_components::ColliderRecord& b,
                              float separation = 0.01f);
    std::optional<math::Vec3> WorldVectorToLocal(const math::Vec3& worldVector,
                                                const math::Mat4& parentWorldTransform);

    std::optional<RayCastHit> RayCastOBB(const Ray& ray, const OBB& obb);
    std::optional<RayCastHit> RayCastSphere(const Ray& ray, const Sphere& sphere);
    std::optional<RayCastHit> RayCastCollider(const Ray& ray, const singleton_components::ColliderRecord& collider);
    std::optional<RayCastHit> RayCastPlane(const Ray& ray, const Plane& plane);

    bool HasLineOfSight(const math::Vec3& eyePos, const OBB& obb, const singleton_components::CollisionComponent* collisionComponent, const std::vector<string::Symbol>& ignoreChannels);
}