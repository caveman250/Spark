#pragma once

#include "spark.h"
#include "engine/net/NetworkTypes.h"

#include <span>

namespace se::ecs
{
    class World;
}

namespace se::net
{
    class Reader;
}

namespace se::net::singleton_components
{
    struct NetworkSessionComponent;
}

namespace se::net::util
{
    // Server authoritative replication of SPARK_MEMBER(Replicated) component members.
    // Members also tagged OwnerAuthority are written by the peer that owns the entity instead.
    // All calls must be made on the main thread, and outside of world updates if they change the session.
    class NetworkUtil
    {
        using Session = singleton_components::NetworkSessionComponent;

    public:
        // A client keeps retrying in the background until the server appears or the attempt times out.
        static bool Connect(Session* session, const ConnectionSettings& settings);
        static void Disconnect(Session* session);

        static bool IsConnected(const Session* session);
        static bool HasAuthority(const Session* session);
        static PeerId GetOwner(const Session* session, const ecs::Id& entity);
        static bool IsLocallyOwned(const Session* session, const ecs::Id& entity);

        // Server only. The entity must be the root of a prefab instance with IdFlags::Replicated.
        static void SetOwner(Session* session, ecs::World& world, const ecs::Id& entity, PeerId owner);
        static std::vector<ecs::Id> GetEntitiesOwnedBy(const Session* session, PeerId owner);

        // Spawns the effect here and, on a server, on every client. Safe to call during world updates.
        static void SpawnParticleSystem(Session* session,
                                        ecs::World& world,
                                        const std::string& path,
                                        const math::Vec3& pos,
                                        const math::Vec3& forward = math::Vec3(0.f, 0.f, 1.f));

        static void Receive(ecs::World& world);
        static void Send(ecs::World& world);

    private:
        static void AcceptPeers(Session* session);
        static void ConnectToServer(Session* session);
        static void ReadPeer(Session* session, ecs::World& world, Peer& peer);
        static bool HandleMessage(Session* session, ecs::World& world, Peer& peer, uint8_t type, Reader& reader);
        static bool HandleState(Session* session, ecs::World& world, const Peer& peer, Reader& reader);
        static bool HandleSpawn(Session* session, ecs::World& world, Reader& reader);
        static void QueueMessage(Peer& peer, uint8_t type, std::span<const std::byte> payload);
        static void FlushPeers(Session* session);
        static void RemoveFailedPeers(Session* session);

        static std::vector<ecs::Id> GetTree(ecs::World& world, const ecs::Id& root);
        static std::vector<std::pair<MemberKey, MemberState>> CaptureMembers(ecs::World& world, const ecs::Id& root);
        static void AttachNetworkComponents(ecs::World& world);
        static void UpdateOwnership(Session* session, ecs::World& world);
        static void SendServerState(Session* session, ecs::World& world);
        static void SendClientState(Session* session, ecs::World& world);
        static void Close(Session* session);
    };
}
