#pragma once

#include "spark.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/Vec3.h"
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
    };

    struct Peer
    {
        Socket socket;
        PeerId id = InvalidPeer;
        bool ready = false;
        bool failed = false;
        std::vector<std::byte> incoming;
        std::vector<std::byte> outgoing;
    };

    struct ParticleEffect
    {
        std::string path;
        math::Vec3 pos;
        math::Vec3 forward;
    };

    // Entity index within the prefab instance, component name, member name.
    using MemberKey = std::tuple<uint16_t, std::string, std::string>;

    struct MemberState
    {
        std::vector<std::byte> data;
        bool ownerAuthority = false;
    };

    struct Replica
    {
        ecs::Id entity;
        PeerId owner = ServerPeer;
        std::string prefab;
        std::map<MemberKey, MemberState> members;
    };
}
