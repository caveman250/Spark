#pragma once

#include "spark.h"
#include "engine/net/NetworkTypes.h"

#include <span>

namespace se::ecs
{
    class SystemUpdateData;
}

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
    // Singleton components have no owner, so OwnerAuthority and Predicted have no effect on them.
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
        static bool HasAuthority(const Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity);
        static PeerId GetOwner(const Session* session, const ecs::Id& entity);
        static bool IsLocallyOwned(const Session* session, const ecs::Id& entity);

        // Server only. The entity must be the root of a prefab instance with IdFlags::Replicated.
        static void SetOwner(Session* session, ecs::World& world, const ecs::Id& entity, PeerId owner);
        static std::vector<ecs::Id> GetEntitiesOwnedBy(const Session* session, PeerId owner);


        static void Receive(ecs::World& world);
        static void Send(ecs::World& world);

        static void SendInput(Session* session, ecs::World& world, const FrameRecord& record);
        static void ApplyInput(Session* session, ecs::World& world, PeerId peer, const InputFrame& frame);
        static std::vector<ecs::Id> GetTree(const ecs::World& world, const ecs::Id& root);
        static ecs::Id FindNode(const ecs::World& world, const Replica& replica, NodeId node);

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

        static bool HandleInput(Peer& peer, Reader& reader);
        static bool HandleAck(Session* session, ecs::World& world, Reader& reader);
        static void SendAck(Session* session, Peer& peer);
        static void SendSingletons(Session* session, const ecs::World& world);
        static bool HandleSingleton(const ecs::World& world, Reader& reader);
        static std::vector<std::pair<MemberKey, MemberState>> CaptureMembers(ecs::World& world, const Replica& replica);
        static bool HandleStructure(Session* session, ecs::World& world, Reader& reader);
        static bool ApplyStructure(Session* session, ecs::World& world, Replica& replica, Reader& reader);
        static void InitNodes(ecs::World& world, Replica& replica);
        static bool HasStructureChanged(ecs::World& world, const Replica& replica);
        static ReplicaNodes CaptureNodes(ecs::World& world, Replica& replica);
        static void AttachNetworkComponents(ecs::World& world);
        static void UpdateOwnership(Session* session, ecs::World& world);
        static void SendServerState(Session* session, ecs::World& world);
        static void RemoveUnpredicted(Session* session, ecs::World& world);
        static void QueueSpawn(const ecs::World& world, Peer& peer, uint32_t netId, const Replica& replica, const SpawnKey& key);
        static void Close(Session* session);
        static void DropStaleReplicas(Session* session, const ecs::World& world);
    };
}
