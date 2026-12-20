#include "CollisionUtil.h"
#include "engine/geo/singleton_components/CollisionComponent.h"

namespace se::geo::util
{
    std::optional<PenetrationInfo> GetMinimumPenetrationAxis(const OBB& a, const OBB& b)
    {
        PenetrationInfo minPen = { {0.f, 0.f, 0.f}, std::numeric_limits<float>::max() };

        auto checkAxis = [&](const math::Vec3& axis)
        {
            float axisSq = math::MagnitudeSquared(axis);
            if (axisSq < 1e-6f) return true;

            math::Vec3 normAxis = math::Normalized(axis);

            float rA = std::abs(a.extents.x) * std::abs(math::Dot(normAxis, a.axes[0]))
                     + std::abs(a.extents.y) * std::abs(math::Dot(normAxis, a.axes[1]))
                     + std::abs(a.extents.z) * std::abs(math::Dot(normAxis, a.axes[2]));

            float rB = std::abs(b.extents.x) * std::abs(math::Dot(normAxis, b.axes[0]))
                     + std::abs(b.extents.y) * std::abs(math::Dot(normAxis, b.axes[1]))
                     + std::abs(b.extents.z) * std::abs(math::Dot(normAxis, b.axes[2]));

            const float signedDistance = math::Dot(normAxis, b.center - a.center);
            const float penetration = (rA + rB) - std::abs(signedDistance);
            if (penetration < -1e-6f)
            {
                return false;
            }

            if (penetration < minPen.depth)
            {
                minPen.depth = std::max(penetration, 0.f);
                minPen.axis = signedDistance < 0.f ? -normAxis : normAxis;
            }
            return true;
        };

        for (int i = 0; i < 3; ++i)
        {
            if (!checkAxis(a.axes[i])) return std::nullopt;
        }
        for (int i = 0; i < 3; ++i)
        {
            if (!checkAxis(b.axes[i])) return std::nullopt;
        }
        for (int i = 0; i < 3; ++i)
        {
            for (int j = 0; j < 3; ++j)
            {
                if (!checkAxis(math::Cross(a.axes[i], b.axes[j]))) return std::nullopt;
            }
        }

        if (minPen.depth == std::numeric_limits<float>::max()) return std::nullopt;
        return minPen;
    }

    std::optional<math::Vec3> WorldVectorToLocal(const math::Vec3& worldVector,
                                                  const math::Mat4& parentWorldTransform)
    {
        const math::Vec3 x(parentWorldTransform[0]);
        const math::Vec3 y(parentWorldTransform[1]);
        const math::Vec3 z(parentWorldTransform[2]);
        const math::Vec3 yz = math::Cross(y, z);
        const math::Vec3 zx = math::Cross(z, x);
        const math::Vec3 xy = math::Cross(x, y);
        const float determinant = math::Dot(x, yz);
        if (std::abs(determinant) < 1e-8f)
        {
            return std::nullopt;
        }

        return math::Vec3(
            math::Dot(worldVector, yz) / determinant,
            math::Dot(worldVector, zx) / determinant,
            math::Dot(worldVector, xy) / determinant);
    }

    bool ResolveCollisionPair(singleton_components::ColliderRecord& a,
                              singleton_components::ColliderRecord& b,
                              const float separation)
    {
        const auto penetration = GetMinimumPenetrationAxis(a.obb, b.obb);
        if (!penetration)
        {
            return false;
        }

        const math::Vec3 correction = penetration->axis * (penetration->depth + separation);
        const math::Vec3 correctionA = a.dynamic && b.dynamic ? correction * -0.5f : correction * -1.f;
        const math::Vec3 correctionB = a.dynamic && b.dynamic ? correction * 0.5f : correction;

        auto applyCorrection = [](singleton_components::ColliderRecord& record, const math::Vec3& worldDelta)
        {
            if (worldDelta == math::Vec3()) return;

            const auto localDelta = WorldVectorToLocal(worldDelta, record.parentWorldTransform);
            if (!localDelta) return;

            record.pos += *localDelta;
            record.worldTransform[3] += math::Vec4(worldDelta, 0.f);
            record.obb.center += worldDelta;
        };

        if (a.dynamic) applyCorrection(a, correctionA);
        if (b.dynamic) applyCorrection(b, correctionB);
        return true;
    }

    std::optional<RayCastHit> RayCastOBB(const Ray& ray, const OBB& obb)
    {
        float tMin = 0.0f;
        float tMax = std::numeric_limits<float>::max();

        math::Vec3 delta = obb.center - ray.origin;

        for (int i = 0; i < 3; ++i)
        {
            const math::Vec3& axis = obb.axes[i];
            float extent = obb.extents[i];

            float e = math::Dot(axis, delta);
            float f = math::Dot(axis, ray.direction);

            if (std::abs(f) > 1e-6f)
            {
                float t1 = (e - extent) / f;
                float t2 = (e + extent) / f;

                if (t1 > t2)
                {
                    std::swap(t1, t2);
                }

                if (t1 > tMin)
                {
                    tMin = t1;
                }
                if (t2 < tMax)
                {
                    tMax = t2;
                }

                if (tMin > tMax)
                {
                    return std::nullopt;
                }
            }
            else
            {
                if (-e - extent > 0.0f || -e + extent < 0.0f)
                {
                    return std::nullopt;
                }
            }
        }

        if (tMax < 0.0f)
        {
            return std::nullopt;
        }

        float hitT = tMin >= 0.0f ? tMin : 0.0f;
        return RayCastHit(ray.origin + ray.direction * hitT);
    }

    std::optional<RayCastHit> RayCastPlane(const Ray& ray,
                                           const Plane& plane)
    {
        const float denom = math::Dot(plane.normal, ray.direction);

        if (std::abs(denom) < 1e-6f * std::max(1.0f, math::Magnitude(plane.center)))
        {
            return std::nullopt;
        }

        const float t = math::Dot(plane.normal, plane.center - ray.origin) / denom;
        return RayCastHit(ray.origin + ray.direction * t);
    }

    bool HasLineOfSight(const math::Vec3& eyePos, const OBB& obb, const singleton_components::CollisionComponent* collisionComponent, const std::vector<string::Symbol>& ignoreChannels)
    {
        se::math::Vec3 targetCenter = obb.center;

        // Use interior offsets based on OBB extents to avoid wall clipping
        se::math::Vec3 samplePoints[3] = {
            targetCenter,                                                                     // Center
            targetCenter + obb.axes[1] * (obb.extents.y * 0.5f),
            targetCenter - obb.axes[1] * (obb.extents.y * 0.5f)
        };

        for (const auto& targetPoint : samplePoints)
        {
            math::Vec3 dir = targetPoint - eyePos;
            float targetDist = math::Magnitude(dir);
            if (targetDist < 1e-4f) return true;

            Ray ray(eyePos, dir / targetDist);
            bool pointObscured = false;

            for (const auto& [id, collider] : collisionComponent->colliders)
            {
                if (std::ranges::contains(ignoreChannels, collider.channel)) continue;

                auto hit = RayCastOBB(ray, collider.obb);
                if (hit.has_value())
                {
                    float hitDist = math::Magnitude(hit.value().intersectionPoint - eyePos);
                    if (hitDist < targetDist - 0.05f)
                    {
                        pointObscured = true;
                        break;
                    }
                }
            }

            if (!pointObscured) return true;
        }

        return false;
    }
}
