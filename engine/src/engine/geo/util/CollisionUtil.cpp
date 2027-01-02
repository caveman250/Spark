#include "CollisionUtil.h"
#include "engine/ecs/System.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/CollisionSettings.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/net/util/NetworkUtil.h"
#include "engine/net/util/SimulationUtil.h"

namespace se::geo::util
{
    using singleton_components::ColliderBody;
    using singleton_components::ColliderPair;
    using singleton_components::ColliderRecord;
    using singleton_components::ColliderShape;
    using singleton_components::CollisionComponent;
    using singleton_components::ContactKey;

    static constexpr float BroadphaseMargin = 0.1f;
    static constexpr float EdgeContactBias = 0.01f;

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

    static float ProjectExtents(const OBB& obb, const math::Vec3& axis)
    {
        return obb.extents.x * std::abs(math::Dot(axis, obb.axes[0]))
             + obb.extents.y * std::abs(math::Dot(axis, obb.axes[1]))
             + obb.extents.z * std::abs(math::Dot(axis, obb.axes[2]));
    }

    static math::Vec3 GetSupportEdge(const OBB& obb, const math::Vec3& direction, const int edgeAxis)
    {
        math::Vec3 point = obb.center;
        for (int i = 0; i < 3; ++i)
        {
            if (i != edgeAxis)
            {
                point += obb.axes[i] * (math::Dot(obb.axes[i], direction) < 0.f ? -obb.extents[i] : obb.extents[i]);
            }
        }
        return point;
    }

    static ContactPoint GetEdgeContact(const OBB& a, const OBB& b, const int edgeA, const int edgeB,
                                       const math::Vec3& normal, const float depth)
    {
        const math::Vec3 pointA = GetSupportEdge(a, normal, edgeA);
        const math::Vec3 pointB = GetSupportEdge(b, -normal, edgeB);
        const math::Vec3& directionA = a.axes[edgeA];
        const math::Vec3& directionB = b.axes[edgeB];
        const math::Vec3 offset = pointA - pointB;
        const float alignment = math::Dot(directionA, directionB);
        const float offsetA = math::Dot(directionA, offset);
        const float offsetB = math::Dot(directionB, offset);
        const float denominator = 1.f - alignment * alignment;
        const float alongA = std::clamp((alignment * offsetB - offsetA) / denominator, -a.extents[edgeA], a.extents[edgeA]);
        const float alongB = std::clamp((offsetB - alignment * offsetA) / denominator, -b.extents[edgeB], b.extents[edgeB]);
        return { (pointA + directionA * alongA + pointB + directionB * alongB) * 0.5f, depth };
    }

    static void ClipPolygon(std::vector<math::Vec3>& polygon, const math::Vec3& normal, const float limit)
    {
        std::vector<math::Vec3> clipped;
        for (size_t i = 0; i < polygon.size(); ++i)
        {
            const auto& current = polygon[i];
            const auto& next = polygon[(i + 1) % polygon.size()];
            const float currentDistance = math::Dot(normal, current) - limit;
            const float nextDistance = math::Dot(normal, next) - limit;
            if (currentDistance <= 0.f)
            {
                clipped.push_back(current);
            }
            if ((currentDistance < 0.f && nextDistance > 0.f) || (currentDistance > 0.f && nextDistance < 0.f))
            {
                clipped.push_back(current + (next - current) * (currentDistance / (currentDistance - nextDistance)));
            }
        }
        polygon = std::move(clipped);
    }

    static void AddReducedPoints(ContactManifold& manifold, std::vector<ContactPoint> points)
    {
        const auto take = [&manifold, &points](const auto& score)
        {
            const auto best = std::ranges::max_element(points, {}, score);
            manifold.points[manifold.count++] = *best;
            points.erase(best);
        };

        if (points.size() > manifold.points.size())
        {
            take([](const ContactPoint& point) { return point.depth; });
        }
        while (!points.empty() && manifold.count < manifold.points.size())
        {
            take([&manifold](const ContactPoint& point)
            {
                float nearest = std::numeric_limits<float>::max();
                for (size_t i = 0; i < manifold.count; ++i)
                {
                    nearest = std::min(nearest, math::MagnitudeSquared(point.position - manifold.points[i].position));
                }
                return nearest;
            });
        }
    }

    static std::optional<ContactManifold> GetBoxBoxManifold(const OBB& a, const OBB& b, const float margin)
    {
        const math::Vec3 delta = b.center - a.center;
        float faceDepth = std::numeric_limits<float>::max();
        int face = 0;
        for (int i = 0; i < 6; ++i)
        {
            const auto& axis = i < 3 ? a.axes[i] : b.axes[i - 3];
            const float depth = ProjectExtents(a, axis) + ProjectExtents(b, axis) - std::abs(math::Dot(axis, delta));
            if (depth < -margin)
            {
                return std::nullopt;
            }
            if (depth < faceDepth - 1e-4f)
            {
                faceDepth = depth;
                face = i;
            }
        }

        float edgeDepth = std::numeric_limits<float>::max();
        math::Vec3 edgeNormal;
        int edgeA = 0;
        int edgeB = 0;
        for (int i = 0; i < 3; ++i)
        {
            for (int j = 0; j < 3; ++j)
            {
                math::Vec3 axis = math::Cross(a.axes[i], b.axes[j]);
                if (math::MagnitudeSquared(axis) < 1e-3f)
                {
                    continue;
                }
                axis = math::Normalized(axis);
                const float depth = ProjectExtents(a, axis) + ProjectExtents(b, axis) - std::abs(math::Dot(axis, delta));
                if (depth < -margin)
                {
                    return std::nullopt;
                }
                if (depth < edgeDepth)
                {
                    edgeDepth = depth;
                    edgeNormal = math::Dot(axis, delta) < 0.f ? -axis : axis;
                    edgeA = i;
                    edgeB = j;
                }
            }
        }

        ContactManifold manifold;
        if (edgeDepth + EdgeContactBias < faceDepth)
        {
            manifold.normal = edgeNormal;
            manifold.points[0] = GetEdgeContact(a, b, edgeA, edgeB, edgeNormal, edgeDepth);
            manifold.count = 1;
            return manifold;
        }

        const bool faceOnA = face < 3;
        const OBB& reference = faceOnA ? a : b;
        const OBB& incident = faceOnA ? b : a;
        const int referenceAxis = face % 3;
        const math::Vec3& axis = reference.axes[referenceAxis];
        const math::Vec3 outward = math::Dot(axis, incident.center - reference.center) < 0.f ? -axis : axis;
        manifold.normal = faceOnA ? outward : -outward;

        int incidentAxis = 0;
        for (int i = 1; i < 3; ++i)
        {
            if (std::abs(math::Dot(incident.axes[i], outward)) > std::abs(math::Dot(incident.axes[incidentAxis], outward)))
            {
                incidentAxis = i;
            }
        }
        const float side = math::Dot(incident.axes[incidentAxis], outward) > 0.f ? -1.f : 1.f;
        const math::Vec3 incidentCenter = incident.center + incident.axes[incidentAxis] * (side * incident.extents[incidentAxis]);
        const int u = (incidentAxis + 1) % 3;
        const int v = (incidentAxis + 2) % 3;
        const math::Vec3 halfU = incident.axes[u] * incident.extents[u];
        const math::Vec3 halfV = incident.axes[v] * incident.extents[v];
        std::vector<math::Vec3> polygon = { incidentCenter + halfU + halfV, incidentCenter - halfU + halfV,
                                            incidentCenter - halfU - halfV, incidentCenter + halfU - halfV };
        for (int i = 1; i < 3; ++i)
        {
            const int sideAxis = (referenceAxis + i) % 3;
            const auto& sideNormal = reference.axes[sideAxis];
            const float center = math::Dot(sideNormal, reference.center);
            ClipPolygon(polygon, sideNormal, center + reference.extents[sideAxis]);
            ClipPolygon(polygon, -sideNormal, reference.extents[sideAxis] - center);
        }

        std::vector<ContactPoint> points;
        for (const auto& vertex : polygon)
        {
            const float depth = reference.extents[referenceAxis] - math::Dot(outward, vertex - reference.center);
            if (depth >= -margin)
            {
                points.push_back({ vertex + outward * (depth * 0.5f), depth });
            }
        }
        if (points.empty())
        {
            return std::nullopt;
        }
        AddReducedPoints(manifold, std::move(points));
        return manifold;
    }

    static std::optional<ContactManifold> GetSphereSphereManifold(const Sphere& a, const Sphere& b, const float margin)
    {
        const math::Vec3 delta = b.center - a.center;
        const float distance = math::Magnitude(delta);
        const float depth = a.radius + b.radius - distance;
        if (depth < -margin)
        {
            return std::nullopt;
        }

        ContactManifold manifold;
        manifold.normal = distance > 1e-6f ? delta / distance : math::Vec3(0.f, 1.f, 0.f);
        manifold.points[0] = { a.center + manifold.normal * (a.radius - depth * 0.5f), depth };
        manifold.count = 1;
        return manifold;
    }

    static std::optional<ContactManifold> GetBoxSphereManifold(const OBB& box, const Sphere& sphere, const float margin)
    {
        const math::Vec3 delta = sphere.center - box.center;
        math::Vec3 closest = box.center;
        float faceDistance = std::numeric_limits<float>::max();
        math::Vec3 faceNormal;
        bool inside = true;
        for (int i = 0; i < 3; ++i)
        {
            const float distance = math::Dot(delta, box.axes[i]);
            closest += box.axes[i] * std::clamp(distance, -box.extents[i], box.extents[i]);
            const float toFace = box.extents[i] - std::abs(distance);
            inside &= toFace > 0.f;
            if (toFace < faceDistance)
            {
                faceDistance = toFace;
                faceNormal = distance < 0.f ? -box.axes[i] : box.axes[i];
            }
        }

        ContactManifold manifold;
        manifold.count = 1;
        const math::Vec3 offset = sphere.center - closest;
        const float distance = math::Magnitude(offset);
        if (inside || distance < 1e-6f)
        {
            manifold.normal = faceNormal;
            manifold.points[0] = { sphere.center, std::max(faceDistance, 0.f) + sphere.radius };
            return manifold;
        }

        const float depth = sphere.radius - distance;
        if (depth < -margin)
        {
            return std::nullopt;
        }
        manifold.normal = offset / distance;
        manifold.points[0] = { closest - manifold.normal * (depth * 0.5f), depth };
        return manifold;
    }

    std::optional<ContactManifold> GetContactManifold(const ColliderRecord& a, const ColliderRecord& b, const float margin)
    {
        if (a.shape == ColliderShape::Sphere && b.shape == ColliderShape::Sphere)
        {
            return GetSphereSphereManifold(a.sphere, b.sphere, margin);
        }
        if (b.shape == ColliderShape::Sphere)
        {
            return GetBoxSphereManifold(a.obb, b.sphere, margin);
        }
        if (a.shape == ColliderShape::Sphere)
        {
            auto manifold = GetBoxSphereManifold(b.obb, a.sphere, margin);
            if (manifold)
            {
                manifold->normal = -manifold->normal;
            }
            return manifold;
        }
        return GetBoxBoxManifold(a.obb, b.obb, margin);
    }

    static std::optional<PenetrationInfo> GetPenetration(const ColliderRecord& a, const ColliderRecord& b)
    {
        if (a.shape == ColliderShape::Box && b.shape == ColliderShape::Box)
        {
            return GetMinimumPenetrationAxis(a.obb, b.obb);
        }
        const auto manifold = GetContactManifold(a, b, 0.f);
        return manifold ? std::optional(PenetrationInfo{ manifold->normal, manifold->points[0].depth }) : std::nullopt;
    }

    void AddCollider(CollisionComponent& collision,
                     const net::singleton_components::NetworkSessionComponent* session,
                     const ecs::SystemUpdateData& updateData,
                     const ecs::Id& entity,
                     const ecs::components::TransformComponent& transform,
                     const bool pushable,
                     ColliderRecord record)
    {
        record.pos = transform.pos;
        record.worldTransform = transform.worldTransform;
        record.parentWorldTransform = transform.parent ? transform.parent->worldTransform : math::Mat4(1.f);
        // What a simulation step does not move is only an obstacle to it, as it will not be rewound.
        record.dynamic = !record.isStatic &&
            (!updateData.GetPass().isSimulating || net::util::NetworkUtil::HasAuthority(session, updateData, entity) ||
             (pushable && net::util::SimulationUtil::CanPush(session, updateData, entity)));

        const std::scoped_lock lock(collision.mutex);
        collision.colliders[entity] = std::move(record);
    }

    void MoveCollider(ColliderRecord& record, const math::Vec3& worldDelta)
    {
        const auto localDelta = WorldVectorToLocal(worldDelta, record.parentWorldTransform);
        if (!localDelta)
        {
            return;
        }

        record.pos += *localDelta;
        record.worldTransform[3] += math::Vec4(worldDelta, 0.f);
        record.obb.center += worldDelta;
        record.sphere.center += worldDelta;
    }

    void FindColliderPairs(CollisionComponent& collision)
    {
        struct Bounds
        {
            math::Vec3 min;
            math::Vec3 max;
            const ecs::Id* entity = nullptr;
            ColliderRecord* record = nullptr;
        };

        std::vector<Bounds> bounds;
        bounds.reserve(collision.colliders.size());
        for (auto& [entity, record] : collision.colliders)
        {
            const math::Vec3 extents(ProjectExtents(record.obb, { 1.f, 0.f, 0.f }) + BroadphaseMargin,
                                     ProjectExtents(record.obb, { 0.f, 1.f, 0.f }) + BroadphaseMargin,
                                     ProjectExtents(record.obb, { 0.f, 0.f, 1.f }) + BroadphaseMargin);
            bounds.push_back({ record.obb.center - extents, record.obb.center + extents, &entity, &record });
        }
        // Entity ids differ between peers, so the order that collisions are found in must not depend on them.
        const auto getKey = [](const ColliderRecord& record)
        {
            return std::tuple(record.obb.center.x, record.obb.center.y, record.obb.center.z);
        };
        std::ranges::sort(bounds, {}, [](const Bounds& entry) { return entry.min.x; });

        const auto& matrix = CollisionSettings::Get().matrix;
        collision.pairs.clear();
        for (size_t i = 0; i < bounds.size(); ++i)
        {
            for (size_t j = i + 1; j < bounds.size() && bounds[j].min.x <= bounds[i].max.x; ++j)
            {
                const bool inOrder = getKey(*bounds[i].record) < getKey(*bounds[j].record);
                const auto& a = bounds[inOrder ? i : j];
                const auto& b = bounds[inOrder ? j : i];
                if ((a.record->isStatic && b.record->isStatic) ||
                    a.min.y > b.max.y || b.min.y > a.max.y || a.min.z > b.max.z || b.min.z > a.max.z ||
                    !matrix.Collides(a.record->channel, b.record->channel))
                {
                    continue;
                }
                collision.pairs.push_back({ *a.entity, *b.entity, a.record, b.record });
            }
        }
        std::ranges::sort(collision.pairs, {}, [&getKey](const ColliderPair& pair) { return std::pair(getKey(*pair.a), getKey(*pair.b)); });
    }

    void AddCollision(CollisionComponent& collision, const ColliderPair& pair)
    {
        pair.a->collisions.push_back(pair.entityB);
        pair.b->collisions.push_back(pair.entityA);

        const auto& first = pair.entityA.id < pair.entityB.id ? pair.entityA : pair.entityB;
        const auto& second = pair.entityA.id < pair.entityB.id ? pair.entityB : pair.entityA;
        const ContactKey key = { first.id, first.generation, second.id, second.generation };
        if (collision.contacts.insert(key).second && !collision.previousContacts.contains(key))
        {
            pair.a->entered.push_back(pair.entityB);
            pair.b->entered.push_back(pair.entityA);
        }
    }

    bool IsPhysicsPair(const ColliderRecord& a, const ColliderRecord& b)
    {
        const auto canPushBack = [](const ColliderRecord& record) { return record.body != ColliderBody::None || record.isStatic; };
        return (a.body == ColliderBody::Dynamic && canPushBack(b)) || (b.body == ColliderBody::Dynamic && canPushBack(a));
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
        const auto penetration = GetPenetration(a, b);
        if (!penetration)
        {
            return false;
        }

        const math::Vec3 correction = penetration->axis * (penetration->depth + separation);
        const math::Vec3 correctionA = a.dynamic && b.dynamic ? correction * -0.5f : correction * -1.f;
        const math::Vec3 correctionB = a.dynamic && b.dynamic ? correction * 0.5f : correction;

        if (a.dynamic) MoveCollider(a, correctionA);
        if (b.dynamic) MoveCollider(b, correctionB);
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

    std::optional<RayCastHit> RayCastSphere(const Ray& ray, const Sphere& sphere)
    {
        const math::Vec3 offset = ray.origin - sphere.center;
        const float a = math::MagnitudeSquared(ray.direction);
        const float b = math::Dot(offset, ray.direction);
        const float c = math::MagnitudeSquared(offset) - sphere.radius * sphere.radius;
        const float discriminant = b * b - a * c;
        if (a <= 0.f || discriminant < 0.f)
        {
            return std::nullopt;
        }

        const float root = std::sqrt(discriminant);
        if (-b + root < 0.f)
        {
            return std::nullopt;
        }
        return RayCastHit(ray.origin + ray.direction * std::max((-b - root) / a, 0.f));
    }

    std::optional<RayCastHit> RayCastCollider(const Ray& ray, const ColliderRecord& collider)
    {
        return collider.shape == ColliderShape::Sphere ? RayCastSphere(ray, collider.sphere) : RayCastOBB(ray, collider.obb);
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

                auto hit = RayCastCollider(ray, collider);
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
