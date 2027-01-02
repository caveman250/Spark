#include "PhysicsSystem.h"

#include "engine/ecs/components/TransformComponent.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/geo/systems/OBBColliderSystem.h"
#include "engine/geo/systems/SphereColliderSystem.h"
#include "engine/geo/util/CollisionUtil.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/net/util/NetworkUtil.h"
#include "engine/net/util/SimulationUtil.h"
#include "engine/physics/components/RigidBodyComponent.h"
#include "engine/physics/singleton_components/PhysicsComponent.h"
#include "engine/physics/util/PhysicsUtil.h"
#include "engine/project/ProjectSettings.h"

namespace se::physics::systems
{
    using components::RigidBodyComponent;
    using geo::singleton_components::ColliderBody;
    using geo::singleton_components::ColliderRecord;
    using geo::singleton_components::CollisionComponent;
    using net::singleton_components::NetworkSessionComponent;
    using Transform = ecs::components::TransformComponent;

    static constexpr int VelocityIterations = 12;
    static constexpr int PositionIterations = 10;
    static constexpr float ContactMargin = 0.02f;
    static constexpr float PenetrationSlop = 0.005f;
    static constexpr float PositionCorrectionRate = 0.3f;
    static constexpr float MaxPositionCorrection = 0.2f;
    static constexpr float RestitutionThreshold = 1.f;
    static constexpr float SleepLinearSpeed = 0.1f;
    static constexpr float SleepAngularSpeed = 0.15f;
    static constexpr float WakeSpeed = 0.3f;
    static constexpr float MaxKinematicSpeed = 100.f;

    struct Body
    {
        ecs::Id entity;
        ColliderRecord* record = nullptr;
        RigidBodyComponent* rigidBody = nullptr;
        Transform* transform = nullptr;
        uint32_t netId = 0;

        math::Vec3 linearVelocity;
        math::Vec3 angularVelocity;
        math::Vec3 centre;
        math::Vec3 shift;
        math::Quat turn;
        math::Vec3 motion;
        math::Vec3 inverseInertia;
        float inverseMass = 0.f;

        bool isDynamic = false;
        bool integrates = false;
        bool canBePushed = false;
        bool active = false;
        bool driven = false;
        bool touching = false;
    };

    struct ContactConstraint
    {
        math::Vec3 offsetA;
        math::Vec3 offsetB;
        std::array<math::Vec3, 2> tangents;
        std::array<float, 2> tangentMasses = {};
        std::array<float, 2> tangentImpulses = {};
        float normalMass = 0.f;
        float normalImpulse = 0.f;
        float targetVelocity = 0.f;
        float depth = 0.f;
    };

    struct Contact
    {
        size_t a = 0;
        size_t b = 0;
        int order = 0;
        math::Vec3 normal;
        float friction = 0.f;
        std::array<ContactConstraint, 4> points;
        size_t count = 0;
    };

    ecs::SystemDeclaration PhysicsSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("PhysicsSystem")
                .WithComponent<RigidBodyComponent>()
                .WithComponent<Transform>()
                .WithSingletonComponent<CollisionComponent>()
                .WithSingletonComponent<const singleton_components::PhysicsComponent>()
                .WithSingletonComponent<const NetworkSessionComponent>()
                .WithDependency<geo::systems::OBBColliderSystem>()
                .WithDependency<geo::systems::SphereColliderSystem>();
    }

    static std::vector<Body> GatherBodies(const ecs::QueryResults& results)
    {
        std::vector<Body> bodies;
        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&bodies](const ecs::SystemUpdateData& updateData)
        {
            auto& colliders = updateData.GetSingletonComponent<CollisionComponent>()->colliders;
            const auto* kinematicPositions = &updateData.GetSingletonComponent<const singleton_components::PhysicsComponent>()->kinematicPositions;
            const auto* session = updateData.GetSingletonComponent<const NetworkSessionComponent>();
            const auto& entities = updateData.GetEntities();
            auto* rigidBodies = updateData.GetComponentArray<RigidBodyComponent>();
            auto* transforms = updateData.GetComponentArray<Transform>();
            const float dt = updateData.GetDeltaTime();
            for (size_t i = 0; i < entities.size(); ++i)
            {
                const auto& entity = entities[i];
                const auto collider = colliders.find(entity);
                if (collider == colliders.end() || transforms[i].parent ||
                    transforms[i].worldTransform[3].x == std::numeric_limits<float>::max())
                {
                    continue;
                }

                Body body = { .entity = entity, .record = &collider->second, .rigidBody = &rigidBodies[i], .transform = &transforms[i] };
                body.centre = body.record->obb.center;
                body.isDynamic = util::IsDynamic(rigidBodies[i]);
                body.record->body = body.isDynamic ? ColliderBody::Dynamic : ColliderBody::Kinematic;
                const bool hasAuthority = net::util::NetworkUtil::HasAuthority(session, updateData, entity);
                if (body.isDynamic)
                {
                    body.record->dynamic = false;
                    body.linearVelocity = rigidBodies[i].linearVelocity;
                    body.angularVelocity = rigidBodies[i].angularVelocity;
                    body.integrates = hasAuthority || net::util::SimulationUtil::IsPushPredicted(session, entity);
                    body.canBePushed = body.integrates || net::util::SimulationUtil::CanPush(session, updateData, entity);
                }
                else if (const auto previous = kinematicPositions->find(entity.id); hasAuthority && dt > 0.f && previous != kinematicPositions->end())
                {
                    const math::Vec3 motion = transforms[i].pos - previous->second;
                    if (math::Magnitude(motion) < MaxKinematicSpeed * dt)
                    {
                        body.motion = motion;
                        body.linearVelocity = motion / dt;
                    }
                }
                bodies.push_back(body);
            }
        });
        return bodies;
    }

    // Entity ids differ between peers, so the order that contacts are solved in must not depend on them.
    static auto GetSortKey(const Body& body)
    {
        const auto& centre = body.record->obb.center;
        return std::tuple(body.netId, centre.x, centre.y, centre.z);
    }

    static std::vector<Contact> FindContacts(CollisionComponent& collision, const NetworkSessionComponent* session,
                                             std::vector<Body>& bodies, const bool isReplay)
    {
        std::unordered_map<uint64_t, uint32_t> netIds;
        for (const auto& [netId, replica] : session->replicas)
        {
            netIds[replica.entity.id] = netId;
        }
        const auto getNetId = [&netIds](const ecs::Id& entity)
        {
            const auto it = netIds.find(entity.id);
            return it != netIds.end() ? it->second : 0;
        };

        std::unordered_map<uint64_t, size_t> indices;
        for (size_t i = 0; i < bodies.size(); ++i)
        {
            indices[bodies[i].entity.id] = i;
            bodies[i].netId = getNetId(bodies[i].entity);
        }
        const auto getIndex = [&indices, &bodies, &getNetId](const ecs::Id& entity, ColliderRecord* record)
        {
            const auto [it, added] = indices.emplace(entity.id, bodies.size());
            if (added)
            {
                bodies.push_back({ .entity = entity, .record = record, .netId = getNetId(entity), .centre = record->obb.center });
            }
            return it->second;
        };

        std::vector<Contact> contacts;
        for (const auto& pair : collision.pairs)
        {
            if (!geo::util::IsPhysicsPair(*pair.a, *pair.b))
            {
                continue;
            }

            size_t a = getIndex(pair.entityA, pair.a);
            size_t b = getIndex(pair.entityB, pair.b);
            if (GetSortKey(bodies[b]) < GetSortKey(bodies[a]))
            {
                std::swap(a, b);
            }
            const auto manifold = geo::util::GetContactManifold(*bodies[a].record, *bodies[b].record, ContactMargin);
            if (!manifold)
            {
                continue;
            }
            if (!isReplay)
            {
                geo::util::AddCollision(collision, pair);
            }

            Contact contact = { .a = a, .b = b, .normal = manifold->normal, .count = manifold->count };
            bodies[a].touching = true;
            bodies[b].touching = true;
            const bool bothDynamic = bodies[a].isDynamic && bodies[b].isDynamic;
            const auto& other = bodies[a].isDynamic ? bodies[b] : bodies[a];
            contact.order = bothDynamic ? 1 : other.motion == math::Vec3() ? 2 : 0;
            for (size_t i = 0; i < manifold->count; ++i)
            {
                contact.points[i].offsetA = manifold->points[i].position - bodies[a].centre;
                contact.points[i].offsetB = manifold->points[i].position - bodies[b].centre;
                contact.points[i].depth = manifold->points[i].depth;
            }
            contacts.push_back(contact);
        }

        // Obstacles that are not moving are last, so that they win when a body is squeezed against one.
        std::ranges::sort(contacts, {}, [&bodies](const Contact& contact)
        {
            return std::tuple(contact.order, GetSortKey(bodies[contact.a]), GetSortKey(bodies[contact.b]));
        });
        return contacts;
    }

    static void ActivateBodies(std::vector<Body>& bodies, const std::vector<Contact>& contacts, const bool isClient)
    {
        std::vector<std::vector<size_t>> neighbours(bodies.size());
        for (const auto& contact : contacts)
        {
            neighbours[contact.a].push_back(contact.b);
            neighbours[contact.b].push_back(contact.a);
        }

        std::vector<size_t> queue;
        for (size_t i = 0; i < bodies.size(); ++i)
        {
            auto& body = bodies[i];
            if (body.isDynamic && body.integrates)
            {
                body.active = !util::IsAsleep(*body.rigidBody) || !body.touching;
                if (body.active && math::Magnitude(body.linearVelocity) > WakeSpeed)
                {
                    queue.push_back(i);
                }
            }
            else if (!body.isDynamic && math::MagnitudeSquared(body.motion) > 1e-10f)
            {
                body.driven = true;
                queue.push_back(i);
            }
        }

        while (!queue.empty())
        {
            const size_t index = queue.back();
            queue.pop_back();
            for (const size_t other : neighbours[index])
            {
                auto& body = bodies[other];
                const bool isNewlyDriven = bodies[index].driven && !body.driven;
                if (!body.isDynamic || !body.canBePushed || (body.active && !isNewlyDriven))
                {
                    continue;
                }
                body.active = true;
                body.driven |= bodies[index].driven;
                if (isClient && !body.integrates)
                {
                    body.integrates = true;
                    body.record->pushed = true;
                }
                queue.push_back(other);
            }
        }
    }

    static math::Vec3 GetPointVelocity(const Body& body, const math::Vec3& offset)
    {
        return body.linearVelocity + math::Cross(body.angularVelocity, offset);
    }

    static float GetInverseEffectiveMass(const Body& body, const math::Vec3& offset, const math::Vec3& direction)
    {
        const math::Vec3 torque = math::Cross(offset, direction);
        return body.inverseMass + math::Dot(torque, util::ApplyInverseInertia(body.inverseInertia, *body.record, torque));
    }

    static void ApplyImpulse(Body& body, const math::Vec3& offset, const math::Vec3& impulse)
    {
        if (body.inverseMass > 0.f)
        {
            body.linearVelocity += impulse * body.inverseMass;
            body.angularVelocity += util::ApplyInverseInertia(body.inverseInertia, *body.record, math::Cross(offset, impulse));
        }
    }

    static void PrepareBodies(std::vector<Body>& bodies, const float dt)
    {
        const math::Vec3 gravity = project::ProjectSettings::Get().gravity;
        for (auto& body : bodies)
        {
            if (!body.active)
            {
                if (body.isDynamic)
                {
                    body.linearVelocity = {};
                    body.angularVelocity = {};
                }
                continue;
            }

            const auto& rigidBody = *body.rigidBody;
            body.inverseMass = 1.f / std::max(rigidBody.mass, 1e-3f);
            body.inverseInertia = util::GetInverseInertia(rigidBody, *body.record);
            if (body.integrates)
            {
                body.linearVelocity += gravity * (rigidBody.gravityScale * dt);
                body.linearVelocity /= 1.f + rigidBody.linearDamping * dt;
                body.angularVelocity /= 1.f + rigidBody.angularDamping * dt;
            }
        }
    }

    static void PrepareContact(Contact& contact, const std::vector<Body>& bodies, const float dt)
    {
        const auto& a = bodies[contact.a];
        const auto& b = bodies[contact.b];
        const auto* bodyA = a.isDynamic ? a.rigidBody : b.rigidBody;
        const auto* bodyB = b.isDynamic ? b.rigidBody : a.rigidBody;
        contact.friction = std::sqrt(std::max(bodyA->friction * bodyB->friction, 0.f));
        const bool isDriven = (a.rigidBody && !a.isDynamic) || (b.rigidBody && !b.isDynamic);
        const float restitution = isDriven ? 0.f : std::max(bodyA->restitution, bodyB->restitution);

        const auto& normal = contact.normal;
        const math::Vec3 reference = std::abs(normal.x) < 0.7f ? math::Vec3(1.f, 0.f, 0.f) : math::Vec3(0.f, 1.f, 0.f);
        const math::Vec3 tangent = math::Normalized(math::Cross(normal, reference));
        const math::Vec3 bitangent = math::Cross(normal, tangent);
        for (size_t i = 0; i < contact.count; ++i)
        {
            auto& point = contact.points[i];
            const auto getMass = [&](const math::Vec3& direction)
            {
                return 1.f / (GetInverseEffectiveMass(a, point.offsetA, direction) + GetInverseEffectiveMass(b, point.offsetB, direction));
            };
            point.normalMass = getMass(normal);
            point.tangents = { tangent, bitangent };
            point.tangentMasses = { getMass(tangent), getMass(bitangent) };

            const float speed = math::Dot(normal, GetPointVelocity(b, point.offsetB) - GetPointVelocity(a, point.offsetA));
            point.targetVelocity = std::min(point.depth, 0.f) / dt;
            if (speed < -RestitutionThreshold && speed < point.targetVelocity)
            {
                point.targetVelocity = std::max(point.targetVelocity, -restitution * speed);
            }
        }
    }

    static void SolveVelocity(Contact& contact, std::vector<Body>& bodies)
    {
        auto& a = bodies[contact.a];
        auto& b = bodies[contact.b];
        const auto apply = [&a, &b](const ContactConstraint& point, const math::Vec3& impulse)
        {
            ApplyImpulse(a, point.offsetA, -impulse);
            ApplyImpulse(b, point.offsetB, impulse);
        };
        const auto getSpeed = [&a, &b](const ContactConstraint& point, const math::Vec3& direction)
        {
            return math::Dot(direction, GetPointVelocity(b, point.offsetB) - GetPointVelocity(a, point.offsetA));
        };

        for (size_t i = 0; i < contact.count; ++i)
        {
            auto& point = contact.points[i];
            const float maxFriction = contact.friction * point.normalImpulse;
            for (size_t j = 0; j < point.tangents.size(); ++j)
            {
                const float previous = point.tangentImpulses[j];
                const float impulse = previous - getSpeed(point, point.tangents[j]) * point.tangentMasses[j];
                point.tangentImpulses[j] = std::clamp(impulse, -maxFriction, maxFriction);
                apply(point, point.tangents[j] * (point.tangentImpulses[j] - previous));
            }
        }
        for (size_t i = 0; i < contact.count; ++i)
        {
            auto& point = contact.points[i];
            const float previous = point.normalImpulse;
            const float impulse = previous + (point.targetVelocity - getSpeed(point, contact.normal)) * point.normalMass;
            point.normalImpulse = std::max(impulse, 0.f);
            apply(point, contact.normal * (point.normalImpulse - previous));
        }
    }

    static float GetRemainingDepth(const Contact& contact, const ContactConstraint& point, const Body& a, const Body& b)
    {
        const auto getMovement = [](const Body& body, const math::Vec3& offset)
        {
            return body.shift + math::Rotate(body.turn, offset) - offset;
        };
        return point.depth - math::Dot(contact.normal, getMovement(b, point.offsetB) - getMovement(a, point.offsetA));
    }

    static void SolvePosition(const Contact& contact, std::vector<Body>& bodies)
    {
        auto& a = bodies[contact.a];
        auto& b = bodies[contact.b];
        const bool isDriven = a.driven || b.driven;
        for (size_t i = 0; i < contact.count; ++i)
        {
            const float depth = GetRemainingDepth(contact, contact.points[i], a, b) - PenetrationSlop;
            if (depth <= 0.f)
            {
                continue;
            }
            const float correction = isDriven ? depth : std::min(depth * PositionCorrectionRate, MaxPositionCorrection);
            const math::Vec3 movement = contact.normal * (correction / (a.inverseMass + b.inverseMass));
            a.shift -= movement * a.inverseMass;
            b.shift += movement * b.inverseMass;
        }
    }

    static void BlockKinematicBody(const Contact& contact, std::vector<Body>& bodies)
    {
        auto& a = bodies[contact.a];
        auto& b = bodies[contact.b];
        auto& body = a.isDynamic ? b : a;
        const float distance = math::Magnitude(body.motion);
        if (!body.rigidBody || body.isDynamic || distance < 1e-5f)
        {
            return;
        }

        const math::Vec3 direction = body.motion / distance;
        const float facing = math::Dot(direction, &body == &a ? contact.normal : -contact.normal);
        if (facing < 0.1f)
        {
            return;
        }
        for (size_t i = 0; i < contact.count; ++i)
        {
            const float depth = GetRemainingDepth(contact, contact.points[i], a, b) - PenetrationSlop * 2.f;
            if (depth > 0.f)
            {
                const float available = distance + math::Dot(body.shift, direction);
                body.shift -= direction * std::clamp(depth / facing, 0.f, std::max(available, 0.f));
            }
        }
    }

    static void WriteBody(Body& body, const float dt)
    {
        if (!body.rigidBody)
        {
            return;
        }
        if (!body.isDynamic)
        {
            if (body.shift != math::Vec3())
            {
                geo::util::MoveCollider(*body.record, body.shift);
            }
            return;
        }
        if (!body.active)
        {
            return;
        }

        auto& rigidBody = *body.rigidBody;
        const float angularSpeed = math::Magnitude(body.angularVelocity);
        if (!body.integrates)
        {
            const bool changed = math::MagnitudeSquared(body.shift) > 1e-8f ||
                math::MagnitudeSquared(body.linearVelocity - rigidBody.linearVelocity) > 1e-5f ||
                math::MagnitudeSquared(body.angularVelocity - rigidBody.angularVelocity) > 1e-5f;
            if (!changed)
            {
                return;
            }
        }

        const bool isSlow = math::Magnitude(body.linearVelocity) < SleepLinearSpeed && angularSpeed < SleepAngularSpeed;
        rigidBody.linearVelocity = body.linearVelocity;
        rigidBody.angularVelocity = body.angularVelocity;
        if (!isSlow || body.driven || !body.touching || !body.integrates)
        {
            rigidBody.sleepTime = 0.f;
        }
        else if (!util::IsAsleep(rigidBody))
        {
            rigidBody.sleepTime += dt;
        }
        if (util::IsAsleep(rigidBody))
        {
            rigidBody.linearVelocity = {};
            rigidBody.angularVelocity = {};
        }

        auto& record = *body.record;
        const math::Vec3 centre = body.centre + body.shift;
        math::Vec3 movement = body.shift;
        if (math::MagnitudeSquared(math::RotationVectorFromQuat(body.turn)) > 1e-14f)
        {
            const math::Vec3 offset = math::Vec3(record.worldTransform[3]) - body.centre;
            movement += math::Rotate(body.turn, offset) - offset;
            for (int i = 0; i < 3; ++i)
            {
                record.worldTransform[i] = math::Vec4(math::Rotate(body.turn, math::Vec3(record.worldTransform[i])), 0.f);
                if (record.shape == geo::singleton_components::ColliderShape::Box)
                {
                    record.obb.axes[i] = math::Rotate(body.turn, record.obb.axes[i]);
                }
            }
            body.transform->rot = math::EulerFromQuat(math::Normalise(math::Multiply(body.turn, math::QuatFromEuler(body.transform->rot))));
        }
        geo::util::MoveCollider(record, movement);
        record.obb.center = centre;
        record.sphere.center = centre;
    }

    void PhysicsSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        GatherBodies(results);
        geo::util::FindColliderPairs(*results.updateData.GetSingletonComponent<CollisionComponent>());
    }

    void PhysicsSystem::OnSimulate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_FUNCTION();

        auto* collision = results.updateData.GetSingletonComponent<CollisionComponent>();
        const auto* session = results.updateData.GetSingletonComponent<const NetworkSessionComponent>();
        const float dt = results.updateData.GetDeltaTime();
        auto bodies = GatherBodies(results);
        geo::util::FindColliderPairs(*collision);
        if (bodies.empty() || dt <= 0.f)
        {
            return;
        }

        auto contacts = FindContacts(*collision, session, bodies, results.updateData.IsReplay());
        ActivateBodies(bodies, contacts, session->role == net::NetworkRole::Client);
        PrepareBodies(bodies, dt);
        std::erase_if(contacts, [&bodies](const Contact& contact) { return !bodies[contact.a].active && !bodies[contact.b].active; });
        for (auto& contact : contacts)
        {
            PrepareContact(contact, bodies, dt);
        }

        for (int i = 0; i < VelocityIterations; ++i)
        {
            for (auto& contact : contacts)
            {
                SolveVelocity(contact, bodies);
            }
        }

        for (auto& body : bodies)
        {
            if (body.active && body.integrates)
            {
                body.shift = body.linearVelocity * dt;
                body.turn = math::QuatFromRotationVector(body.angularVelocity * dt);
            }
        }

        for (int i = 0; i < PositionIterations; ++i)
        {
            for (const auto& contact : contacts)
            {
                SolvePosition(contact, bodies);
            }
        }
        for (const auto& contact : contacts)
        {
            BlockKinematicBody(contact, bodies);
        }
        for (auto& body : bodies)
        {
            WriteBody(body, dt);
        }
    }
}
