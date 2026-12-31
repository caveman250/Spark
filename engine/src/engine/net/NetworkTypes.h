#pragma once

#include "spark.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/Vec3.h"
#include "engine/net/SimulationTypes.h"
#include "engine/net/Socket.h"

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
        uint32_t latencyMilliseconds = 2000;
        uint32_t jitterMilliseconds = 0;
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
        uint32_t ackFrame = 0;
        uint32_t sentAckFrame = 0;
        std::set<uint32_t> syncedReplicas;
    };

    using MemberKey = std::tuple<uint16_t, std::string, std::string>;

    struct MemberState
    {
        std::vector<std::byte> data;
        bool ownerAuthority = false;
        bool predicted = false;
    };

    struct Replica
    {
        ecs::Id entity;
        PeerId owner = ServerPeer;
        std::string prefab;
        std::vector<std::byte> description;
        std::map<MemberKey, MemberState> members;
        bool predicted = false;
        SpawnKey spawnKey = {};
        uint64_t effect = 0;
    };
}
