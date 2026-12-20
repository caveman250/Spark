#include "editor/util/ViewportUtil.h"
#include "engine/geo/OBB.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/geo/util/MeshUtil.h"
#include "engine/math/util/ViewportUtil.h"

#include <iostream>

namespace
{
    bool NearlyEqual(const float a, const float b)
    {
        return std::abs(a - b) < 1e-4f;
    }

    bool NearlyEqual(const se::math::Vec3& a, const se::math::Vec3& b)
    {
        return NearlyEqual(a.x, b.x) && NearlyEqual(a.y, b.y) && NearlyEqual(a.z, b.z);
    }

    void Check(const bool condition, const char* message, int& failures)
    {
        if (!condition)
        {
            std::cerr << message << '\n';
            ++failures;
        }
    }
}

int main()
{
    using namespace se;
    int failures = 0;

    const geo::OBB zeroScaled = geo::OBB::FromExtentsAndTransform(
        math::Vec3(1.f), math::Scale(math::Vec3(0.f, 3.f, 4.f)));
    Check(NearlyEqual(zeroScaled.extents.x, 0.f)
              && NearlyEqual(zeroScaled.extents.y, 3.f)
              && NearlyEqual(zeroScaled.extents.z, 4.f),
          "zero-scaled axes must produce zero extents", failures);

    const math::Vec3 localCenter(1.f, -2.f, 0.5f);
    const math::Vec3 localExtents(1.f, 2.f, 0.5f);
    const math::Mat4 world = math::Translation(math::Vec3(4.f, 5.f, 6.f))
        * math::Rotation(math::Vec3(0.f, 45.f, 0.f))
        * math::Scale(math::Vec3(2.f, 3.f, 4.f));
    const geo::OBB transformed = geo::OBB::FromExtentsAndTransform(localExtents, world, localCenter);
    const math::Vec3 expectedCenter(world * math::Vec4(localCenter, 1.f));
    Check(transformed.center == expectedCenter, "OBB must transform its local center", failures);
    Check(NearlyEqual(math::Magnitude(transformed.axes[0]), 1.f)
              && NearlyEqual(math::Magnitude(transformed.axes[1]), 1.f)
              && NearlyEqual(math::Magnitude(transformed.axes[2]), 1.f)
              && NearlyEqual(math::Dot(transformed.axes[0], transformed.axes[1]), 0.f),
          "transformed OBB axes must remain orthonormal", failures);
    Check(NearlyEqual(transformed.extents.x, 2.f)
              && NearlyEqual(transformed.extents.y, 6.f)
              && NearlyEqual(transformed.extents.z, 2.f),
          "OBB extents must include transformed scale", failures);

    const std::vector<math::Vec3> legacyMeshVertices = {
        math::Vec3(-4.f, 2.f, -1.f),
        math::Vec3(2.f, 8.f, 3.f),
        math::Vec3(0.f, 5.f, 1.f)
    };
    const geo::OBB recoveredMeshOBB = geo::util::GetMeshOBB({}, legacyMeshVertices);
    Check(NearlyEqual(recoveredMeshOBB.center, math::Vec3(-1.f, 5.f, 1.f))
              && NearlyEqual(recoveredMeshOBB.extents, math::Vec3(3.f, 3.f, 2.f)),
          "legacy meshes must recover OBB bounds from offset vertices", failures);

    const math::Mat4 legacyMeshTransform = math::Translation(math::Vec3(3.f, -2.f, 5.f))
        * math::Rotation(math::Vec3(15.f, 35.f, -10.f))
        * math::Scale(math::Vec3(2.f, 0.5f, 1.5f));
    const geo::OBB transformedLegacyMeshOBB = geo::OBB::FromExtentsAndTransform(
        recoveredMeshOBB.extents, legacyMeshTransform, recoveredMeshOBB.center);
    const geo::Ray transformedLegacyMeshRay(
        transformedLegacyMeshOBB.center + transformedLegacyMeshOBB.axes[2] * (transformedLegacyMeshOBB.extents.z + 2.f),
        -transformedLegacyMeshOBB.axes[2]);
    const auto transformedLegacyMeshHit = geo::util::RayCastOBB(transformedLegacyMeshRay, transformedLegacyMeshOBB);
    Check(transformedLegacyMeshHit.has_value()
              && math::Magnitude(transformedLegacyMeshHit->intersectionPoint
                  - (transformedLegacyMeshOBB.center + transformedLegacyMeshOBB.axes[2] * transformedLegacyMeshOBB.extents.z)) < 1e-4f,
          "rays must hit recovered mesh OBBs after rotation and scale", failures);
    const geo::Ray transformedLegacyMeshMissRay(
        transformedLegacyMeshOBB.center + transformedLegacyMeshOBB.axes[0] * (transformedLegacyMeshOBB.extents.x + 2.f)
            + transformedLegacyMeshOBB.axes[2] * 2.f,
        -transformedLegacyMeshOBB.axes[2]);
    Check(!geo::util::RayCastOBB(transformedLegacyMeshMissRay, transformedLegacyMeshOBB),
          "rays outside recovered transformed mesh OBBs must miss", failures);

    geo::OBB validStoredBounds;
    validStoredBounds.center = math::Vec3(12.f, -3.f, 5.f);
    validStoredBounds.extents = math::Vec3(2.f, 4.f, 6.f);
    Check(geo::util::GetMeshOBB(validStoredBounds, { math::Vec3(-1.f), math::Vec3(1.f) }) == validStoredBounds,
          "existing mesh OBB bounds must not be overwritten", failures);

    const geo::OBB emptyMeshOBB = geo::util::GetMeshOBB({}, {});
    Check(NearlyEqual(emptyMeshOBB.center, math::Vec3{})
              && NearlyEqual(emptyMeshOBB.extents, math::Vec3{}),
          "empty meshes must retain safe zero bounds", failures);

    const geo::OBB pointMeshOBB = geo::util::GetMeshOBB(
        {}, { math::Vec3(7.f, -2.f, 3.f) });
    Check(NearlyEqual(pointMeshOBB.center, math::Vec3(7.f, -2.f, 3.f))
              && NearlyEqual(pointMeshOBB.extents, math::Vec3{}),
          "point-sized meshes must keep a finite center and zero extents", failures);

    const geo::OBB flatMeshOBB = geo::util::GetMeshOBB(
        {}, { math::Vec3(2.f, -3.f, 4.f), math::Vec3(6.f, 1.f, 4.f) });
    Check(NearlyEqual(flatMeshOBB.center, math::Vec3(4.f, -1.f, 4.f))
              && NearlyEqual(flatMeshOBB.extents, math::Vec3(2.f, 2.f, 0.f)),
          "flat meshes must retain their non-zero dimensions and zero-thickness axis", failures);

    const math::IntVec2 viewportTopLeft(100, 50);
    const math::Vec2 viewportCenter = editor::util::GetViewportRelativeMousePosition(500, 350, viewportTopLeft);
    Check(NearlyEqual(viewportCenter.x, 400.f) && NearlyEqual(viewportCenter.y, 300.f),
          "editor mouse coordinates must be viewport-relative rather than framebuffer-scaled", failures);
    const math::Vec3 viewportCameraPosition{};
    const math::Mat4 viewportView(1.f);
    const math::Mat4 viewportProjection(1.f);
    const math::Vec3 viewportRayDirection = math::util::ScreenRay(
        viewportCenter, viewportCameraPosition, viewportView, viewportProjection, math::Vec4(0.f, 0.f, 800.f, 600.f));
    const geo::Ray viewportRay(viewportCameraPosition, viewportRayDirection);
    geo::OBB viewportTarget;
    viewportTarget.center = math::Vec3(0.f, 0.f, 2.f);
    viewportTarget.extents = math::Vec3(0.5f);
    Check(geo::util::RayCastOBB(viewportRay, viewportTarget).has_value(),
          "viewport-center editor rays must hit centered objects regardless of framebuffer scaling", failures);
    const math::Vec3 incorrectlyScaledRayDirection = math::util::ScreenRay(
        math::Vec2(800.f, 600.f), viewportCameraPosition, viewportView, viewportProjection, math::Vec4(0.f, 0.f, 800.f, 600.f));
    Check(!geo::util::RayCastOBB(geo::Ray(viewportCameraPosition, incorrectlyScaledRayDirection), viewportTarget),
          "framebuffer-scaled editor coordinates must not be used with logical viewport dimensions", failures);

    geo::OBB first;
    first.extents = math::Vec3(1.f);
    geo::OBB overlapping;
    overlapping.center = math::Vec3(1.5f, 0.f, 0.f);
    overlapping.extents = math::Vec3(1.f);
    const auto penetration = geo::util::GetMinimumPenetrationAxis(first, overlapping);
    Check(penetration.has_value()
              && NearlyEqual(penetration->depth, 0.5f)
              && penetration->axis == math::Vec3(1.f, 0.f, 0.f),
          "SAT must return the minimum positive penetration", failures);

    geo::OBB separated = overlapping;
    separated.center = math::Vec3(3.f, 0.f, 0.f);
    Check(!geo::util::GetMinimumPenetrationAxis(first, separated).has_value(),
          "SAT must reject separated OBBs", failures);

    const geo::OBB rotatedThinA = geo::OBB::FromExtentsAndTransform(
        math::Vec3(2.f, 0.1f, 0.1f), math::Rotation(math::Vec3(0.f, 45.f, 0.f)));
    const geo::OBB rotatedThinB = geo::OBB::FromExtentsAndTransform(
        math::Vec3(2.f, 0.1f, 0.1f),
        math::Translation(rotatedThinA.axes[2] * 0.5f) * math::Rotation(math::Vec3(0.f, 45.f, 0.f)));
    Check(!geo::util::GetMinimumPenetrationAxis(rotatedThinA, rotatedThinB).has_value(),
          "SAT must reject separated rotated thin OBBs", failures);

    geo::OBB rayTarget = geo::OBB::FromExtentsAndTransform(
        math::Vec3(1.f, 0.5f, 0.5f),
        math::Translation(math::Vec3(3.f, 0.f, 0.f)) * math::Rotation(math::Vec3(0.f, 45.f, 0.f)));
    geo::Ray ray;
    ray.origin = rayTarget.center + rayTarget.axes[0] * 2.f;
    ray.direction = -rayTarget.axes[0];
    const auto hit = geo::util::RayCastOBB(ray, rayTarget);
    Check(hit.has_value()
              && math::Magnitude(hit->intersectionPoint
                  - (rayTarget.center + rayTarget.axes[0] * rayTarget.extents.x)) < 1e-4f,
          "ray cast must hit a rotated OBB on its oriented face", failures);

    geo::singleton_components::ColliderRecord moving;
    moving.dynamic = true;
    moving.obb.extents = math::Vec3(1.f);
    moving.parentWorldTransform = math::Scale(math::Vec3(2.f, 1.f, 1.f));
    moving.worldTransform = moving.parentWorldTransform;

    geo::singleton_components::ColliderRecord firstWall;
    firstWall.obb.center = math::Vec3(1.5f, 0.f, 0.f);
    firstWall.obb.extents = math::Vec3(1.f);

    geo::singleton_components::ColliderRecord secondWall;
    secondWall.obb.center = math::Vec3(-2.4f, 0.f, 0.f);
    secondWall.obb.extents = math::Vec3(1.f);

    Check(geo::util::ResolveCollisionPair(moving, firstWall),
          "first sequential collision must resolve", failures);
    Check(moving.obb.center.x < 0.f
              && NearlyEqual(moving.worldTransform[3].x, moving.obb.center.x)
              && NearlyEqual(moving.pos.x * 2.f, moving.worldTransform[3].x),
          "collision resolution must update world OBB and convert displacement to parent space", failures);

    const float beforeSecondCollision = moving.obb.center.x;
    Check(geo::util::GetMinimumPenetrationAxis(moving.obb, secondWall.obb).has_value()
              && geo::util::ResolveCollisionPair(moving, secondWall)
              && moving.obb.center.x > beforeSecondCollision,
          "later collision pairs must use the OBB updated by earlier resolution", failures);

    return failures == 0 ? 0 : 1;
}