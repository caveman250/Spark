#pragma once

#include "spark.h"
#include "engine/geo/Plane.h"
#include "engine/geo/Ray.h"
#include "engine/geo/OBB.h"

namespace se::geo::singleton_components
{
    struct CollisionComponent;
    struct ColliderRecord;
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

    std::optional<PenetrationInfo> GetMinimumPenetrationAxis(const OBB& a, const OBB& b);
    bool ResolveCollisionPair(singleton_components::ColliderRecord& a,
                              singleton_components::ColliderRecord& b,
                              float separation = 0.01f);
    std::optional<math::Vec3> WorldVectorToLocal(const math::Vec3& worldVector,
                                                const math::Mat4& parentWorldTransform);

    std::optional<RayCastHit> RayCastOBB(const Ray& ray, const OBB& obb);
    std::optional<RayCastHit> RayCastPlane(const Ray& ray, const Plane& plane);

    bool HasLineOfSight(const math::Vec3& eyePos, const OBB& obb, const singleton_components::CollisionComponent* collisionComponent, const std::vector<string::Symbol>& ignoreChannels);
}