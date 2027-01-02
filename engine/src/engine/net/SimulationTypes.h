#pragma once

#include "spark.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/Vec3.h"

#include <chrono>
#include <deque>
#include <set>

namespace se::net
{
    using NodeId = uint32_t;
    using MemberName = std::pair<std::string, std::string>;
    using MemberValues = std::map<MemberName, std::vector<std::byte>>;

    struct SimulatedEntity
    {
        ecs::Id entity;
        math::Vec3 pos;
        math::Vec3 rot;
        math::Vec3 beforePos;
        math::Vec3 beforeRot;
        math::Vec3 errorPos;
        math::Vec3 errorRot;
        bool synced = false;
        bool pushed = false;
        uint32_t pushFrame = 0;
        double pushTime = 0;
    };

    struct TransformSnapshot
    {
        ecs::Id entity;
        math::Vec3 pos;
        math::Vec3 rot;
    };

    struct TickMotion
    {
        ecs::Id entity;
        math::Vec3 previousPos;
        math::Vec3 previousRot;
        math::Vec3 pos;
        math::Vec3 rot;
        math::Vec3 errorPos;
        math::Vec3 errorRot;
        math::Vec3 presentedPos;
        math::Vec3 presentedRot;
    };

    struct PredictedImpulse
    {
        ecs::Id entity;
        math::Vec3 impulse;
        math::Vec3 offset;
    };

    struct FrameRecord
    {
        uint32_t frame = 0;
        float deltaTime = 0.f;
        std::map<uint64_t, MemberValues> inputs;
        std::map<uint64_t, MemberValues> states;
        std::vector<PredictedImpulse> impulses;
    };

    struct InputValue
    {
        uint32_t netId = 0;
        NodeId node = 0;
        MemberName name;
        std::vector<std::byte> data;
    };

    struct InputFrame
    {
        uint32_t frame = 0;
        float deltaTime = 0.f;
        std::vector<InputValue> values;
    };

    struct PredictedSpawn
    {
        uint32_t frame = 0;
        uint32_t system = 0;
        uint16_t index = 0;
        ecs::Id entity;
        bool confirmed = false;
    };

    struct SpawnKey
    {
        uint32_t peer = 0;
        uint32_t frame = 0;
        uint32_t system = 0;
        uint16_t index = 0;
    };

    struct TransformSample
    {
        double time = 0;
        math::Vec3 pos;
        math::Vec3 rot;
    };

    struct ServerState
    {
        ecs::Id entity;
        MemberValues values;
    };

    struct SimulationState
    {
        uint32_t frame = 0;
        float deltaTime = 0.f;
        double time = 0;
        std::map<uint64_t, SimulatedEntity> entities;
        std::unordered_map<uint64_t, ServerState> serverStates;
        std::vector<TransformSnapshot> previousTransforms;
        std::unordered_map<uint64_t, TickMotion> motions;
        std::deque<FrameRecord> history;
        std::vector<PredictedImpulse> pendingImpulses;
        std::vector<uint32_t> impulseFrames;
        std::vector<PredictedSpawn> predictedSpawns;
        std::unordered_map<uint64_t, SpawnKey> spawnKeys;
        std::unordered_map<uint32_t, uint16_t> spawnCounts;
        std::unordered_map<uint64_t, std::chrono::steady_clock::time_point> effects;
        std::unordered_map<uint64_t, uint64_t> effectKeys;
        bool stepping = false;

        bool replaying = false;
        uint32_t replayFrom = 0;
        uint32_t ackFrame = 0;

        std::map<std::pair<uint32_t, NodeId>, std::deque<TransformSample>> samples;
        double serverTime = 0;
        double renderTime = 0;

        uint32_t rollbacks = 0;
        float statsTimer = 0.f;
    };
}
