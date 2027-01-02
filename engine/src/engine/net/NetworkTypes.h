#pragma once

#include "spark.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/Vec3.h"
#include "engine/net/SimulationTypes.h"
#include "engine/net/Socket.h"

#include <limits>

namespace se::net
{
    using PeerId = uint32_t;
    constexpr PeerId ServerPeer = 0;
    constexpr PeerId InvalidPeer = 0xffffffff;

    enum class NetworkRole
    {
        Offline,
        Server,
        Client
    };

    struct ConnectionSettings
    {
        NetworkRole role = NetworkRole::Server;
        // The interface to listen on for a server, the server to join for a client. IPv4 only.
        std::string address = "127.0.0.1";
        uint16_t port = 27015;
        // Delay added to outgoing data, for testing.
        uint32_t latencyMilliseconds = 0;
        uint32_t jitterMilliseconds = 0;
    };

    struct InputBuffer
    {
        uint32_t targetTicks = 2;
        bool filling = true;
        bool catchingUp = false;
        float step = 0.f;
        float clock = 0.f;
        float lowest = std::numeric_limits<float>::max();
        float reviewTimer = 0.f;
    };

    struct Peer
    {
        Socket socket;
        PeerId id = InvalidPeer;
        bool ready = false;
        bool failed = false;
        std::vector<std::byte> incoming;
        std::vector<std::byte> outgoing;
        std::vector<std::byte> sending;
        std::deque<std::pair<std::chrono::steady_clock::time_point, std::vector<std::byte>>> delayed;

        std::deque<InputFrame> inputs;
        std::vector<InputFrame> frameInputs;
        float inputCredit = 0.f;
        InputBuffer inputBuffer;
        uint32_t ackFrame = 0;
        uint32_t sentAckFrame = 0;
        std::set<uint32_t> syncedReplicas;
    };

    using MemberKey = std::tuple<NodeId, std::string, std::string>;

    struct MemberState
    {
        std::vector<std::byte> data;
        bool ownerAuthority = false;
        bool predicted = false;
    };

    struct ReplicaNode
    {
        ecs::Id entity;
        NodeId parent = 0;
        std::map<uint64_t, std::vector<std::byte>> components;
    };

    using ReplicaNodes = std::map<NodeId, ReplicaNode>;

    struct Replica
    {
        ecs::Id entity;
        PeerId owner = ServerPeer;
        std::string prefab;
        std::map<MemberKey, MemberState> members;
        ReplicaNodes nodes;
        ReplicaNodes spawnNodes;
        NodeId nextNode = 1;
        std::vector<ecs::Id> unclaimed;
        bool predicted = false;
        SpawnKey spawnKey = {};
        uint64_t effect = 0;
    };
}
