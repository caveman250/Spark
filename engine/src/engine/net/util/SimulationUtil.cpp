#include "spark.h"

#include "SimulationUtil.h"

#include "NetworkUtil.h"
#include "engine/Application.h"
#include "engine/ecs/Prefab.h"
#include "engine/ecs/SystemUpdateData.h"
#include "engine/ecs/World.h"
#include "engine/ecs/components/ParentComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/util/TransformUtil.h"
#include "engine/geo/components/OBBColliderComponent.h"
#include "engine/geo/components/SphereColliderComponent.h"
#include "engine/geo/singleton_components/CollisionComponent.h"
#include "engine/net/NetSerialization.h"
#include "engine/net/components/NetworkComponent.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/particles/util/ParticleUtil.h"
#include "engine/physics/components/RigidBodyComponent.h"
#include "engine/physics/util/PhysicsUtil.h"
#include "engine/reflect/Reflect.h"

#include <numeric>

namespace se::net::util
{
    using RigidBody = physics::components::RigidBodyComponent;
    using Transform = ecs::components::TransformComponent;

    static constexpr size_t MaxHistory = 1024;
    static constexpr float MaxInputCredit = 1.f;
    static constexpr float MaxInputBacklog = 0.5f;
    static constexpr uint32_t MinBufferedTicks = 2;
    static constexpr uint32_t MaxBufferedTicks = 6;
    static constexpr float CatchUpThreshold = 0.1f;
    static constexpr float CatchUpRate = 2.f;
    static constexpr float BufferReviewInterval = 2.f;
    static constexpr float InputTimeEpsilon = 1e-4f;
    static constexpr double InterpolationDelay = 0.1;
    static constexpr double MaxInterpolationDrift = 0.5;
    static constexpr float MaxSmoothedError = 3.f;
    static constexpr float ErrorDecayPerSecond = 10.f;
    static constexpr double PushReleaseDelay = 0.5;
    static constexpr std::chrono::seconds EffectMemory{ 10 };
    static constexpr float PushedPositionTolerance = 0.02f;
    static constexpr float PushedRotationTolerance = 2.f;
    static constexpr float PushedVelocityTolerance = 0.25f;
    static constexpr float PushedTimeTolerance = 2.f / 60.f;
    static constexpr float ImpulseConfirmTime = 0.1f;

    static MemberValues CaptureValues(ecs::World& world, const ecs::Id& entity, const bool inputs)
    {
        MemberValues values;
        for (const auto& componentId : world.GetComponentIds(entity))
        {
            auto* component = static_cast<ecs::Component*>(world.GetComponent(entity, componentId));
            const auto* type = static_cast<reflect::Class*>(component->GetReflectType());
            for (const auto& member : type->members)
            {
                if (inputs ? !member.ownerAuthority : !member.predicted)
                {
                    continue;
                }

                Writer writer;
                if (SPARK_VERIFY(WriteReflected(writer, member.type, member.get(component)), "Type of a replicated member is not supported"))
                {
                    values[{ type->name, member.name }] = writer.Data();
                }
            }
        }
        return values;
    }

    static void ApplyValues(ecs::World& world, const ecs::Id& entity, const MemberValues& values)
    {
        for (const auto& componentId : world.GetComponentIds(entity))
        {
            auto* component = static_cast<ecs::Component*>(world.GetComponent(entity, componentId));
            auto* type = static_cast<reflect::Class*>(component->GetReflectType());
            for (const auto& member : type->members)
            {
                if (const auto it = values.find({ type->name, member.name }); it != values.end())
                {
                    Reader reader(it->second);
                    ReadReflected(reader, member.type, member.get(component));
                }
            }
        }
    }

    static Transform* FindTransform(ecs::World& world, const ecs::Id& entity)
    {
        const auto component = Transform::GetComponentId();
        return world.HasComponent(entity, component) ? static_cast<Transform*>(world.GetComponent(entity, component)) : nullptr;
    }

    static const RigidBody* FindDynamicBody(ecs::World& world, const ecs::Id& entity)
    {
        if (!world.HasComponent(entity, RigidBody::GetComponentId()))
        {
            return nullptr;
        }
        const auto* body = static_cast<const RigidBody*>(world.GetComponent(entity, RigidBody::GetComponentId()));
        return physics::util::IsDynamic(*body) ? body : nullptr;
    }

    template <typename Collider>
    static bool HasPushableCollider(ecs::World& world, const ecs::Id& entity)
    {
        if (!world.HasComponent(entity, Collider::GetComponentId()))
        {
            return false;
        }
        const auto* collider = static_cast<const Collider*>(world.GetComponent(entity, Collider::GetComponentId()));
        return collider->pushable && collider->dynamic;
    }

    static bool IsPushable(ecs::World& world, const ecs::Id& entity)
    {
        return FindDynamicBody(world, entity) ||
               HasPushableCollider<geo::components::OBBColliderComponent>(world, entity) ||
               HasPushableCollider<geo::components::SphereColliderComponent>(world, entity);
    }

    static bool IsPushedBy(ecs::World& world,
                           const geo::singleton_components::CollisionComponent& collisions,
                           const ecs::Id& entity,
                           const math::Vec3& pos,
                           const std::vector<std::pair<ecs::Id, math::Vec3>>& pushers)
    {
        const auto record = collisions.colliders.find(entity);
        if (record == collisions.colliders.end())
        {
            return false;
        }
        if (record->second.body == geo::singleton_components::ColliderBody::Dynamic)
        {
            return record->second.pushed;
        }

        return std::ranges::any_of(pushers, [&](const auto& pusher)
        {
            const auto& [other, before] = pusher;
            const auto* transform = world.IsAlive(other) ? FindTransform(world, other) : nullptr;
            // Contact alone is not a push, as something may have run into a pusher that is standing still.
            return transform && std::ranges::contains(record->second.collisions, other) &&
                   math::Dot(transform->pos - before, pos - before) > 1e-6f;
        });
    }

    static float ShortestDelta(const float from, const float to)
    {
        return std::remainder(to - from, 360.f);
    }

    static math::Vec3 ShortestDelta(const math::Vec3& from, const math::Vec3& to)
    {
        return { ShortestDelta(from.x, to.x), ShortestDelta(from.y, to.y), ShortestDelta(from.z, to.z) };
    }

    static bool IsYawOnly(const math::Vec3& rot)
    {
        return rot.x == 0.f && rot.z == 0.f;
    }

    static math::Vec3 BlendRotation(const math::Vec3& from, const math::Vec3& to, const float alpha)
    {
        const math::Vec3 delta = ShortestDelta(from, to);
        const int changedAxes = (delta.x != 0.f) + (delta.y != 0.f) + (delta.z != 0.f);
        if (changedAxes <= 1)
        {
            return from + delta * alpha;
        }
        return math::EulerFromQuat(math::Nlerp(math::QuatFromEuler(from), math::QuatFromEuler(to), alpha));
    }

    static math::Vec3 GetRotationError(const math::Vec3& from, const math::Vec3& to)
    {
        if (IsYawOnly(from) && IsYawOnly(to))
        {
            return ShortestDelta(from, to);
        }
        const auto turn = math::Multiply(math::QuatFromEuler(to), math::Conjugate(math::QuatFromEuler(from)));
        return math::RotationVectorFromQuat(turn) * math::Degrees(1.f);
    }

    static math::Vec3 AddRotationError(const math::Vec3& rot, const math::Vec3& error)
    {
        if (error == math::Vec3() || (IsYawOnly(rot) && IsYawOnly(error)))
        {
            return rot + error;
        }
        const auto turn = math::QuatFromRotationVector(error * math::Radians(1.f));
        return math::EulerFromQuat(math::Multiply(turn, math::QuatFromEuler(rot)));
    }

    static math::Vec3 ReadVector(const MemberValues& values, const MemberName& name)
    {
        math::Vec3 vector;
        if (const auto it = values.find(name); it != values.end())
        {
            Reader reader(it->second);
            ReadReflected(reader, math::Vec3::GetReflection(), &vector);
        }
        return vector;
    }

    static bool IsPushedStateClose(const MemberValues& predicted, const MemberValues& actual)
    {
        const MemberName pos = { "TransformComponent", "pos" };
        const MemberName rot = { "TransformComponent", "rot" };
        const MemberName linear = { "RigidBodyComponent", "linearVelocity" };
        const MemberName angular = { "RigidBodyComponent", "angularVelocity" };

        const float speed = math::Magnitude(ReadVector(actual, linear));
        const float spin = math::Magnitude(ReadVector(actual, angular));
        const auto isClose = [&](const MemberName& name, const float tolerance)
        {
            return math::Magnitude(ReadVector(predicted, name) - ReadVector(actual, name)) <= tolerance;
        };
        return isClose(pos, PushedPositionTolerance + speed * PushedTimeTolerance) &&
               math::Magnitude(GetRotationError(ReadVector(predicted, rot), ReadVector(actual, rot))) <=
                   PushedRotationTolerance + math::Degrees(spin) * PushedTimeTolerance &&
               isClose(linear, PushedVelocityTolerance + speed * 0.1f) &&
               isClose(angular, PushedVelocityTolerance + spin * 0.1f);
    }

    static InputFrame TakeInput(Peer& peer)
    {
        auto input = std::move(peer.inputs.front());
        peer.inputs.pop_front();
        return input;
    }

    static float GetQueuedTime(const Peer& peer)
    {
        return std::accumulate(peer.inputs.begin(), peer.inputs.end(), 0.f, [](const float total, const InputFrame& input)
        {
            return total + input.deltaTime;
        });
    }

    static void DropUnaffordableInputs(Peer& peer, const float target)
    {
        float queued = GetQueuedTime(peer);
        if (queued <= MaxInputBacklog)
        {
            return;
        }
        while (queued > target + InputTimeEpsilon && peer.inputs.front().deltaTime > peer.inputCredit + InputTimeEpsilon)
        {
            queued -= TakeInput(peer).deltaTime;
        }
    }

    static void SelectInputs(Peer& peer, const float deltaTime)
    {
        auto& buffer = peer.inputBuffer;
        peer.frameInputs.clear();
        peer.inputCredit = std::min(peer.inputCredit + deltaTime, MaxInputCredit);
        if (!peer.inputs.empty())
        {
            buffer.step = std::max(deltaTime, peer.inputs.front().deltaTime);
        }

        const float target = static_cast<float>(buffer.targetTicks) * buffer.step;
        if (buffer.filling)
        {
            if (peer.inputs.empty() || GetQueuedTime(peer) + InputTimeEpsilon < target)
            {
                return;
            }
            buffer = { .targetTicks = buffer.targetTicks, .filling = false, .step = buffer.step, .clock = buffer.step - deltaTime };
        }

        DropUnaffordableInputs(peer, target);
        const float queued = GetQueuedTime(peer);
        if (queued > target + CatchUpThreshold)
        {
            buffer.catchingUp = true;
        }
        else if (queued <= target + InputTimeEpsilon)
        {
            buffer.catchingUp = false;
        }
        buffer.clock += deltaTime * (buffer.catchingUp ? CatchUpRate : 1.f);

        buffer.reviewTimer += deltaTime;
        if (buffer.reviewTimer >= BufferReviewInterval)
        {
            if (buffer.lowest + InputTimeEpsilon >= buffer.step * 2.f)
            {
                buffer.clock += buffer.step;
                buffer.targetTicks = std::max(buffer.targetTicks - 1, MinBufferedTicks);
            }
            buffer.lowest = std::numeric_limits<float>::max();
            buffer.reviewTimer = 0.f;
        }

        while (!peer.inputs.empty() && peer.inputs.front().deltaTime <= std::min(buffer.clock, peer.inputCredit) + InputTimeEpsilon)
        {
            auto input = TakeInput(peer);
            buffer.clock -= input.deltaTime;
            peer.inputCredit -= input.deltaTime;
            peer.ackFrame = input.frame;
            peer.frameInputs.push_back(std::move(input));
        }

        if (peer.inputs.empty() && buffer.clock + InputTimeEpsilon >= buffer.step)
        {
            buffer.filling = true;
            buffer.targetTicks = std::min(buffer.targetTicks + 1, MaxBufferedTicks);
        }
        buffer.clock = std::min(buffer.clock, buffer.step * CatchUpRate);
        buffer.lowest = std::min(buffer.lowest, GetQueuedTime(peer));
    }

    static void CaptureTransforms(ecs::World& world, std::vector<TransformSnapshot>& snapshots)
    {
        snapshots.clear();
        const auto declaration = ecs::SystemDeclaration().WithComponent<const Transform>();
        world.RunQuery(declaration.componentUsage, declaration.variantComponentUsage, declaration.singletonComponentUsage,
                       [&snapshots](const ecs::QueryResults& results)
        {
            ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [&snapshots](const ecs::SystemUpdateData& updateData)
            {
                const auto& entities = updateData.GetEntities();
                const auto* transforms = updateData.GetComponentArray<const Transform>();
                for (size_t i = 0; i < entities.size(); ++i)
                {
                    snapshots.push_back({ entities[i], transforms[i].pos, transforms[i].rot });
                }
            });
        });
    }

    static TickMotion CreateMotion(const ecs::Id& entity,
                                   const math::Vec3& previousPos,
                                   const math::Vec3& previousRot,
                                   const Transform& transform)
    {
        return { .entity = entity,
                 .previousPos = previousPos, .previousRot = previousRot,
                 .pos = transform.pos, .rot = transform.rot,
                 .errorPos = {}, .errorRot = {},
                 .presentedPos = transform.pos, .presentedRot = transform.rot };
    }

    static void RecordMotions(ecs::World& world, SimulationState& simulation)
    {
        simulation.motions.clear();
        for (const auto& previous : simulation.previousTransforms)
        {
            const auto* transform = world.IsAlive(previous.entity) ? FindTransform(world, previous.entity) : nullptr;
            if (transform && (transform->pos != previous.pos || transform->rot != previous.rot))
            {
                simulation.motions.emplace(previous.entity.id, CreateMotion(previous.entity, previous.pos, previous.rot, *transform));
            }
        }
    }

    static void AdoptExternalChanges(TickMotion& motion, const Transform& transform)
    {
        if (transform.pos != motion.presentedPos)
        {
            motion.previousPos = transform.pos;
            motion.pos = transform.pos;
        }
        if (transform.rot != motion.presentedRot)
        {
            motion.previousRot = transform.rot;
            motion.rot = transform.rot;
        }
    }

    static void RebuildWorldTransforms(ecs::World& world, const ecs::Id& entity, math::Mat4 parentWorldTransform)
    {
        if (auto* transform = FindTransform(world, entity))
        {
            transform->transform = ecs::util::BuildLocalTransform(*transform);
            transform->worldTransform = parentWorldTransform * transform->transform;
            parentWorldTransform = transform->worldTransform;
        }
        for (const auto& child : world.GetChildren(entity))
        {
            RebuildWorldTransforms(world, child, parentWorldTransform);
        }
    }

    static bool IsPredictedSpawn(const singleton_components::NetworkSessionComponent* session, const ecs::Id& entity)
    {
        const auto* world = Application::Get()->GetWorld();
        return std::ranges::any_of(session->simulation.predictedSpawns, [world, &entity](const PredictedSpawn& spawn)
        {
            return spawn.entity == entity && world->IsAlive(spawn.entity);
        });
    }

    static uint64_t GetEffectKey(const singleton_components::NetworkSessionComponent* session,
                                 const ecs::Id& entity,
                                 const std::string& path)
    {
        const auto& simulation = session->simulation;
        const bool client = session->role == NetworkRole::Client;
        uint64_t key = 14695981039346656037ull;
        const auto add = [&key](const uint64_t value) { key = (key ^ value) * 1099511628211ull; };
        for (const char c : path)
        {
            add(static_cast<uint8_t>(c));
        }
        const auto addSpawn = [&add](const SpawnKey& spawn)
        {
            add(spawn.peer);
            add(spawn.frame);
            add(spawn.system);
            add(spawn.index);
        };

        if (client)
        {
            for (const auto& spawn : simulation.predictedSpawns)
            {
                if (spawn.entity == entity)
                {
                    addSpawn({ session->localPeer, spawn.frame, spawn.system, spawn.index });
                    return key;
                }
            }
        }
        else if (const auto it = simulation.spawnKeys.find(entity.id); it != simulation.spawnKeys.end())
        {
            addSpawn(it->second);
            return key;
        }

        for (const auto& [netId, replica] : session->replicas)
        {
            if (replica.entity == entity)
            {
                if (replica.spawnKey.frame != 0)
                {
                    addSpawn(replica.spawnKey);
                }
                else
                {
                    add(netId);
                }
                return key;
            }
        }

        if (client)
        {
            return 0;
        }
        add(entity.id);
        add(entity.generation);
        return key;
    }

    bool SimulationUtil::SpawnEffect(Session* session,
                                     const ecs::Id& cause,
                                     const std::string& path,
                                     const math::Vec3& pos,
                                     const math::Vec3& forward)
    {
        auto& simulation = session->simulation;
        const uint64_t key = GetEffectKey(session, cause, path);
        const auto now = std::chrono::steady_clock::now();
        std::erase_if(simulation.effects, [now](const auto& effect) { return now - effect.second > EffectMemory; });
        if (key == 0 || !simulation.effects.emplace(key, now).second)
        {
            return false;
        }

        const bool client = session->role == NetworkRole::Client;
        auto* world = Application::Get()->GetWorld();
        const auto entity = particles::util::SpawnParticleSystem(world->GetDefaultScene(), path, pos, forward, !client);
        if (session->role == NetworkRole::Server)
        {
            simulation.effectKeys[entity.id] = key;
        }
        return true;
    }

    bool SimulationUtil::CanSimulate(const Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity)
    {
        const auto& pass = updateData.GetPass();
        const bool client = session->role == NetworkRole::Client;
        if (!pass.isSimulating)
        {
            return !client || IsPredictedSpawn(session, entity);
        }

        if (!client)
        {
            return NetworkUtil::GetOwner(session, entity) == pass.owner;
        }

        if (!pass.isReplay && IsPredictedSpawn(session, entity))
        {
            return true;
        }
        const auto it = session->simulation.entities.find(entity.id);
        return NetworkUtil::IsLocallyOwned(session, entity) && it != session->simulation.entities.end() && it->second.synced;
    }

    bool SimulationUtil::CanPush(const Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity)
    {
        if (!entity.HasFlag(ecs::IdFlags::Replicated) || NetworkUtil::GetOwner(session, entity) != ServerPeer)
        {
            return false;
        }
        if (session->role != NetworkRole::Client || !updateData.GetPass().isReplay)
        {
            return true;
        }

        return IsPushPredicted(session, entity);
    }

    bool SimulationUtil::IsPushPredicted(const Session* session, const ecs::Id& entity)
    {
        const auto it = session->simulation.entities.find(entity.id);
        return session->role == NetworkRole::Client && it != session->simulation.entities.end() &&
               it->second.entity == entity && it->second.pushed;
    }

    static void StartPushPrediction(ecs::World& world, SimulationState& simulation, const ecs::Id& entity)
    {
        const auto& transform = *FindTransform(world, entity);
        auto state = CaptureValues(world, entity, false);
        if (const auto received = simulation.serverStates.find(entity.id);
            received != simulation.serverStates.end() && received->second.entity == entity)
        {
            for (const auto& [name, value] : received->second.values)
            {
                state[name] = value;
            }
        }
        for (auto& record : simulation.history)
        {
            record.states[entity.id] = state;
        }

        auto& simulated = simulation.entities[entity.id];
        simulated = { .entity = entity };
        simulated.pos = transform.pos;
        simulated.rot = transform.rot;
        simulated.synced = true;
        simulated.pushed = true;
    }

    bool SimulationUtil::PredictImpulse(ecs::World& world, const PredictedImpulse& impulse)
    {
        auto* session = world.GetSingletonComponent<Session>();
        auto& simulation = session->simulation;
        const auto& entity = impulse.entity;
        const bool local = NetworkUtil::IsLocallyOwned(session, entity);
        if (!NetworkUtil::IsConnected(session) || !entity.HasFlag(ecs::IdFlags::Replicated) ||
            (!local && NetworkUtil::GetOwner(session, entity) != ServerPeer))
        {
            return false;
        }

        if (!local)
        {
            auto& simulated = simulation.entities[entity.id];
            if (simulated.entity != entity || !simulated.pushed)
            {
                StartPushPrediction(world, simulation, entity);
            }
            simulated.pushFrame = simulation.frame;
            simulated.pushTime = simulation.time;
            simulation.impulseFrames.push_back(simulation.frame);
        }
        simulation.pendingImpulses.push_back(impulse);
        return true;
    }

    uint32_t SimulationUtil::HashSystemName(const std::string_view name)
    {
        uint32_t hash = 2166136261u;
        for (const char c : name)
        {
            hash = (hash ^ static_cast<uint8_t>(c)) * 16777619u;
        }
        return hash;
    }

    std::optional<ecs::NewPrefab> SimulationUtil::SpawnPredicted(Session* session,
                                                                 const ecs::SystemUpdateData& updateData,
                                                                 const std::string& prefab,
                                                                 const math::Vec3& pos)
    {

        const auto asset = asset::AssetManager::Get()->GetAsset<ecs::Prefab>(prefab);
        return SpawnPredicted(session, updateData, asset, pos);
    }

    std::optional<ecs::NewPrefab> SimulationUtil::SpawnPredicted(Session* session,
                                            const ecs::SystemUpdateData& updateData,
                                            const asset::AssetReference<ecs::Prefab>& prefab,
                                            const math::Vec3& pos)
    {
        return SpawnPredicted(session, updateData, prefab.GetAsset(), pos);
    }

    std::optional<ecs::NewPrefab> SimulationUtil::SpawnPredicted(Session* session,
                                            const ecs::SystemUpdateData& updateData,
                                            const std::shared_ptr<ecs::Prefab>& prefab,
                                            const math::Vec3& pos)
    {
        if (updateData.IsReplay())
        {
            return std::nullopt;
        }

        auto* world = Application::Get()->GetWorld();
        auto spawned = world->InstantiatePrefab(world->GetDefaultScene(), prefab, &pos, nullptr, nullptr, false);
        Track(session, updateData, spawned.GetEntity());
        return spawned;
    }

    std::optional<ecs::Id> SimulationUtil::SpawnPredicted(Session* session, const ecs::SystemUpdateData& updateData,
                                                          const std::function<ecs::Id()>& create)
    {
        if (updateData.IsReplay())
        {
            return std::nullopt;
        }

        const auto entity = create();
        Track(session, updateData, entity);
        return entity;
    }

    void SimulationUtil::Track(Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity)
    {
        const auto& pass = updateData.GetPass();
        if (!SPARK_VERIFY(pass.isSimulating, "SpawnPredicted may only be called from OnSimulate"))
        {
            return;
        }

        const uint16_t index = session->simulation.spawnCounts[pass.system]++;
        if (session->role == NetworkRole::Client)
        {
            session->simulation.predictedSpawns.push_back({ pass.frame, pass.system, index, entity, false });
        }
        else if (pass.owner != ServerPeer)
        {
            session->simulation.spawnKeys[entity.id] = { pass.owner, pass.frame, pass.system, index };
        }
    }

    void SimulationUtil::Reset(Session* session)
    {
        session->simulation = {};
    }

    void SimulationUtil::Simulate(ecs::World& world)
    {
        SPARK_PROFILE_FUNCTION();
        auto* session = world.GetSingletonComponent<Session>();
        auto& simulation = session->simulation;
        if (!simulation.stepping)
        {
            return;
        }

        const auto step = [&world, &simulation](const ecs::SystemPass& pass)
        {
            simulation.spawnCounts.clear();
            world.RunSimulationStep(pass);
            physics::util::CaptureKinematicPositions(world);
        };

        if (session->role == NetworkRole::Client)
        {
            if (simulation.replaying)
            {
                std::map<uint64_t, std::pair<ecs::Id, MemberValues>> owned;
                for (const auto& [id, simulated] : simulation.entities)
                {
                    if (simulated.synced && world.IsAlive(simulated.entity))
                    {
                        owned[id] = { simulated.entity, CaptureValues(world, simulated.entity, true) };
                    }
                }

                for (auto& record : simulation.history)
                {
                    if (record.frame <= simulation.replayFrom)
                    {
                        continue;
                    }

                    for (const auto& [id, entry] : owned)
                    {
                        if (const auto inputs = record.inputs.find(id); inputs != record.inputs.end())
                        {
                            ApplyValues(world, entry.first, inputs->second);
                        }
                    }
                    step({ .deltaTime = record.deltaTime, .frame = record.frame, .owner = session->localPeer,
                           .isSimulating = true, .isReplay = true });
                    for (const auto& impulse : record.impulses)
                    {
                        physics::util::ApplyImpulseAtOffset(world, impulse.entity, impulse.impulse, impulse.offset);
                    }
                    for (const auto& [id, entry] : owned)
                    {
                        if (world.IsAlive(entry.first))
                        {
                            record.states[id] = CaptureValues(world, entry.first, false);
                        }
                    }
                }

                for (const auto& [id, entry] : owned)
                {
                    if (world.IsAlive(entry.first))
                    {
                        ApplyValues(world, entry.first, entry.second);
                    }
                }

                for (auto& previous : simulation.previousTransforms)
                {
                    if (!owned.contains(previous.entity.id) || !world.IsAlive(previous.entity))
                    {
                        continue;
                    }
                    if (const auto* transform = FindTransform(world, previous.entity))
                    {
                        previous.pos = transform->pos;
                        previous.rot = transform->rot;
                    }
                }
            }

            std::vector<std::pair<ecs::Id, math::Vec3>> pushable;
            for (const auto& [netId, replica] : session->replicas)
            {
                if (replica.owner == ServerPeer && world.IsAlive(replica.entity) && IsPushable(world, replica.entity))
                {
                    if (const auto* transform = FindTransform(world, replica.entity))
                    {
                        pushable.emplace_back(replica.entity, transform->pos);
                        if (!simulation.entities.contains(replica.entity.id))
                        {
                            auto& state = simulation.serverStates[replica.entity.id];
                            if (state.entity != replica.entity)
                            {
                                state = { .entity = replica.entity, .values = CaptureValues(world, replica.entity, false) };
                            }
                        }
                    }
                }
            }

            std::vector<std::pair<ecs::Id, math::Vec3>> pushers;
            for (const auto& [id, simulated] : simulation.entities)
            {
                if (!simulated.pushed && simulated.synced && world.IsAlive(simulated.entity) &&
                    NetworkUtil::IsLocallyOwned(session, simulated.entity))
                {
                    pushers.emplace_back(simulated.entity, FindTransform(world, simulated.entity)->pos);
                }
            }

            step({ .deltaTime = simulation.deltaTime, .frame = simulation.frame, .owner = session->localPeer, .isSimulating = true });

            const auto* collisions = world.GetSingletonComponent<geo::singleton_components::CollisionComponent>();
            for (const auto& [entity, before] : pushable)
            {
                const auto* transform = world.IsAlive(entity) ? FindTransform(world, entity) : nullptr;
                const auto* body = transform ? FindDynamicBody(world, entity) : nullptr;
                const bool isMoving = body && IsPushPredicted(session, entity) && !physics::util::IsAsleep(*body);
                if (!transform || (!isMoving && ((!body && math::MagnitudeSquared(transform->pos - before) < 1e-8f) ||
                                                 !IsPushedBy(world, *collisions, entity, before, pushers))))
                {
                    continue;
                }

                auto& simulated = simulation.entities[entity.id];
                if (!simulated.pushed)
                {
                    StartPushPrediction(world, simulation, entity);
                }
                simulated.pushFrame = simulation.frame;
                simulated.pushTime = simulation.time;
            }
            return;
        }

        step({ .deltaTime = simulation.deltaTime, .frame = simulation.frame, .owner = ServerPeer, .isSimulating = true });
        for (const auto& peer : session->peers)
        {
            for (const auto& input : peer->frameInputs)
            {
                NetworkUtil::ApplyInput(session, world, peer->id, input);
                step({ .deltaTime = input.deltaTime, .frame = input.frame, .owner = peer->id, .isSimulating = true });
            }
        }
    }

    void SimulationUtil::Restore(ecs::World& world)
    {
        auto& simulation = world.GetSingletonComponent<Session>()->simulation;
        std::erase_if(simulation.motions, [&world](const auto& entry)
        {
            return !world.IsAlive(entry.second.entity) || !FindTransform(world, entry.second.entity);
        });
        for (auto& [id, motion] : simulation.motions)
        {
            auto* transform = FindTransform(world, motion.entity);
            AdoptExternalChanges(motion, *transform);
            transform->pos = motion.pos;
            transform->rot = motion.rot;
            motion.presentedPos = motion.pos;
            motion.presentedRot = motion.rot;
        }

        for (const auto& [id, motion] : simulation.motions)
        {
            const auto& entity = motion.entity;
            const auto parent = world.GetParent(entity);
            const auto* transform = parent != ecs::InvalidEntity && world.IsAlive(parent) ? FindTransform(world, parent) : nullptr;
            RebuildWorldTransforms(world, entity, transform ? transform->worldTransform : math::Mat4(1.f));
        }
    }

    void SimulationUtil::SkipTime(ecs::World& world, const float seconds)
    {
        for (const auto& peer : world.GetSingletonComponent<Session>()->peers)
        {
            peer->inputCredit += seconds;
        }
    }

    void SimulationUtil::BeginTick(ecs::World& world, const float deltaTime)
    {
        world.ProcessAllPending();
        auto* session = world.GetSingletonComponent<Session>();
        auto& simulation = session->simulation;
        const bool client = session->role == NetworkRole::Client;

        CaptureTransforms(world, simulation.previousTransforms);
        physics::util::CaptureKinematicPositions(world);
        simulation.stepping = true;
        if (client)
        {
            for (const auto& root : NetworkUtil::GetEntitiesOwnedBy(session, session->localPeer))
            {
                if (!world.IsAlive(root))
                {
                    continue;
                }
                for (const auto& entity : NetworkUtil::GetTree(world, root))
                {
                    const auto* transform = FindTransform(world, entity);
                    auto& simulated = simulation.entities[entity.id];
                    if (transform && !world.IsAlive(simulated.entity))
                    {
                        simulated = { .entity = entity };
                        simulated.pos = transform->pos;
                        simulated.rot = transform->rot;
                    }
                }
            }
        }

        ++simulation.frame;
        simulation.time += deltaTime;
        simulation.deltaTime = deltaTime;

        for (const auto& peer : session->peers)
        {
            SelectInputs(*peer, deltaTime);
        }
    }

    void SimulationUtil::EndTick(ecs::World& world)
    {
        world.ProcessAllPending();
        auto* session = world.GetSingletonComponent<Session>();
        auto& simulation = session->simulation;
        simulation.stepping = false;
        RecordMotions(world, simulation);
        std::erase_if(simulation.entities, [&world, &simulation](const auto& entry)
        {
            const auto& simulated = entry.second;
            const bool released = simulated.pushed && simulated.pushFrame <= simulation.ackFrame &&
                                  simulation.time - simulated.pushTime > PushReleaseDelay;
            const auto state = simulation.serverStates.find(entry.first);
            if (released && world.IsAlive(simulated.entity) && state != simulation.serverStates.end())
            {
                ApplyValues(world, simulated.entity, state->second.values);
            }
            return released || !world.IsAlive(simulated.entity);
        });

        std::erase_if(simulation.serverStates, [&world](const auto& entry) { return !world.IsAlive(entry.second.entity); });

        auto impulses = std::exchange(simulation.pendingImpulses, {});
        if (session->role != NetworkRole::Client || !NetworkUtil::IsConnected(session))
        {
            return;
        }

        FrameRecord record = { .frame = simulation.frame, .deltaTime = simulation.deltaTime, .inputs = {}, .states = {},
                               .impulses = std::move(impulses) };
        for (auto& [id, simulated] : simulation.entities)
        {
            const bool local = NetworkUtil::IsLocallyOwned(session, simulated.entity);
            if (!local && !simulated.pushed)
            {
                continue;
            }

            if (local)
            {
                record.inputs[id] = CaptureValues(world, simulated.entity, true);
            }
            if (!simulated.synced)
            {
                continue;
            }
            record.states[id] = CaptureValues(world, simulated.entity, false);

            const auto* transform = FindTransform(world, simulated.entity);
            simulated.pos = transform->pos;
            simulated.rot = transform->rot;

            if (simulation.replaying && !simulation.history.empty())
            {
                const auto previous = simulation.history.back().states.find(id);
                if (previous == simulation.history.back().states.end())
                {
                    continue;
                }

                const auto current = CaptureValues(world, simulated.entity, false);
                ApplyValues(world, simulated.entity, previous->second);
                const math::Vec3 errorPos = simulated.beforePos - transform->pos;
                const math::Vec3 errorRot = GetRotationError(transform->rot, simulated.beforeRot);
                ApplyValues(world, simulated.entity, current);

                if (math::MagnitudeSquared(errorPos) > 1e-8f || math::MagnitudeSquared(errorRot) > 1e-4f)
                {
                    ++simulation.rollbacks;
                }
                const bool smooth = math::MagnitudeSquared(errorPos) < MaxSmoothedError * MaxSmoothedError;
                simulated.errorPos = smooth ? simulated.errorPos + errorPos : math::Vec3();
                simulated.errorRot = smooth ? simulated.errorRot + errorRot : math::Vec3();
            }
        }
        simulation.replaying = false;

        NetworkUtil::SendInput(session, world, record);
        simulation.history.push_back(std::move(record));
        if (simulation.history.size() > MaxHistory)
        {
            simulation.history.pop_front();
        }
    }

    void SimulationUtil::Reconcile(ecs::World& world, const uint32_t ackFrame, const std::map<uint64_t, MemberValues>& owned)
    {
        auto* session = world.GetSingletonComponent<Session>();
        auto& simulation = session->simulation;
        simulation.ackFrame = ackFrame;
        std::map<uint64_t, MemberValues> states;
        for (const auto& [id, state] : owned)
        {
            const auto it = simulation.entities.find(id);
            if (it != simulation.entities.end() && world.IsAlive(it->second.entity))
            {
                states.emplace(id, state);
            }
        }

        while (!simulation.history.empty() && simulation.history.front().frame < ackFrame)
        {
            simulation.history.pop_front();
        }

        const FrameRecord* acked = !simulation.history.empty() && simulation.history.front().frame == ackFrame
            ? &simulation.history.front()
            : nullptr;

        // The server may land the same hit a few ticks earlier or later, which would undo or repeat it here.
        const auto window = static_cast<uint32_t>(std::ceil(ImpulseConfirmTime / Application::Get()->GetTickInterval()));
        std::erase_if(simulation.impulseFrames, [&](const uint32_t frame) { return frame + window < ackFrame; });
        const bool isConfirmingImpulse = std::ranges::any_of(simulation.impulseFrames, [&](const uint32_t frame)
        {
            return frame <= ackFrame + window;
        });

        for (const auto& [netId, replica] : session->replicas)
        {
            const auto it = simulation.entities.find(replica.entity.id);
            const auto received = simulation.serverStates.find(replica.entity.id);
            if (it == simulation.entities.end() || !it->second.pushed || !world.IsAlive(it->second.entity) ||
                received == simulation.serverStates.end())
            {
                continue;
            }

            auto state = CaptureValues(world, it->second.entity, false);
            for (const auto& [name, value] : received->second.values)
            {
                state[name] = value;
            }
            if (isConfirmingImpulse && acked && acked->states.contains(it->first))
            {
                state = acked->states.at(it->first);
            }
            states.insert_or_assign(it->first, std::move(state));
        }

        const bool mispredicted = std::ranges::any_of(states, [&](const auto& entry)
        {
            const auto& [id, state] = entry;
            const auto& simulated = simulation.entities.at(id);
            if (!simulated.synced || !acked || !acked->states.contains(id))
            {
                return true;
            }
            const auto& predicted = acked->states.at(id);
            return predicted != state && !(simulated.pushed && FindDynamicBody(world, simulated.entity) && IsPushedStateClose(predicted, state));
        });
        if (!mispredicted)
        {
            return;
        }

        for (const auto& [id, state] : states)
        {
            auto& simulated = simulation.entities.at(id);
            if (!simulation.replaying)
            {
                simulated.beforePos = simulated.pos;
                simulated.beforeRot = simulated.rot;
            }

            ApplyValues(world, simulated.entity, state);
            const auto* transform = FindTransform(world, simulated.entity);
            simulated.pos = transform->pos;
            simulated.rot = transform->rot;
            simulated.synced = true;

            for (auto& record : simulation.history)
            {
                record.states[id] = state;
            }
        }
        simulation.replaying = true;
        simulation.replayFrom = ackFrame;
    }

    void SimulationUtil::Interpolate(ecs::World& world, const float deltaTime)
    {
        auto* session = world.GetSingletonComponent<Session>();
        auto& simulation = session->simulation;
        if (simulation.serverTime == 0)
        {
            return;
        }

        const double target = simulation.serverTime - InterpolationDelay;
        simulation.renderTime += deltaTime;
        const double drift = target - simulation.renderTime;
        simulation.renderTime = std::abs(drift) > MaxInterpolationDrift ? target : simulation.renderTime + drift * std::min(1.f, deltaTime * 2.f);

        for (auto it = simulation.samples.begin(); it != simulation.samples.end();)
        {
            const auto [netId, id] = it->first;
            auto& samples = it->second;
            const auto replica = session->replicas.find(netId);
            const auto entity = replica != session->replicas.end() ? NetworkUtil::FindNode(world, replica->second, id) : ecs::Id(ecs::InvalidEntity);
            if (entity == ecs::InvalidEntity)
            {
                it = simulation.samples.erase(it);
                continue;
            }

            auto* transform = FindTransform(world, entity);
            while (samples.size() > 1 && samples[1].time <= simulation.renderTime)
            {
                samples.pop_front();
            }

            if (transform && !samples.empty() && !simulation.entities.contains(entity.id))
            {
                const auto& from = samples.front();
                if (samples.size() == 1)
                {
                    transform->pos = from.pos;
                    transform->rot = from.rot;
                }
                else
                {
                    const auto& to = samples[1];
                    const auto alpha = static_cast<float>(std::clamp((simulation.renderTime - from.time) / (to.time - from.time), 0.0, 1.0));
                    transform->pos = from.pos + (to.pos - from.pos) * alpha;
                    transform->rot = BlendRotation(from.rot, to.rot, alpha);
                }
            }
            ++it;
        }
    }

    void SimulationUtil::Present(ecs::World& world, const float alpha, const float deltaTime)
    {
        world.ProcessAllPending();
        auto* session = world.GetSingletonComponent<Session>();
        auto& simulation = session->simulation;
        const bool client = session->role == NetworkRole::Client;

        const float decay = std::exp(-ErrorDecayPerSecond * deltaTime);
        for (auto& [id, simulated] : simulation.entities)
        {
            const auto* transform = world.IsAlive(simulated.entity) ? FindTransform(world, simulated.entity) : nullptr;
            if (!client || !transform || !simulated.synced ||
                (!simulated.pushed && !NetworkUtil::IsLocallyOwned(session, simulated.entity)))
            {
                continue;
            }

            simulated.errorPos *= decay;
            simulated.errorRot *= decay;
            auto motion = simulation.motions.find(id);
            if (motion == simulation.motions.end())
            {
                if (math::MagnitudeSquared(simulated.errorPos) < 1e-8f && math::MagnitudeSquared(simulated.errorRot) < 1e-4f)
                {
                    continue;
                }
                motion = simulation.motions.emplace(id, CreateMotion(simulated.entity, transform->pos, transform->rot, *transform)).first;
            }
            motion->second.errorPos = simulated.errorPos;
            motion->second.errorRot = simulated.errorRot;
        }

        for (auto& [id, motion] : simulation.motions)
        {
            auto* transform = world.IsAlive(motion.entity) ? FindTransform(world, motion.entity) : nullptr;
            if (!transform)
            {
                continue;
            }

            AdoptExternalChanges(motion, *transform);
            transform->pos = motion.previousPos + (motion.pos - motion.previousPos) * alpha + motion.errorPos;
            transform->rot = AddRotationError(BlendRotation(motion.previousRot, motion.rot, alpha), motion.errorRot);
            motion.presentedPos = transform->pos;
            motion.presentedRot = transform->rot;
        }

        if (!client || deltaTime <= 0.f)
        {
            return;
        }

        Interpolate(world, deltaTime);

        simulation.statsTimer += deltaTime;
        if (simulation.statsTimer >= 5.f)
        {
            if (Application::Get()->HasArgument("-netstats"))
            {
                debug::Log::Info("Network: {} rollbacks in the last {:.0f}s, {} unacknowledged frames",
                                 simulation.rollbacks, simulation.statsTimer, simulation.history.size());
            }
            simulation.rollbacks = 0;
            simulation.statsTimer = 0.f;
        }
    }
}
