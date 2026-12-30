#include "spark.h"

#include "NetworkUtil.h"

#include "engine/net/NetSerialization.h"
#include "engine/net/components/NetworkComponent.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/asset/AssetManager.h"
#include "engine/ecs/Prefab.h"
#include "engine/ecs/World.h"
#include "engine/ecs/components/ParentComponent.h"
#include "engine/io/VFS.h"
#include "engine/particles/util/ParticleUtil.h"
#include "engine/reflect/Reflect.h"

namespace se::net::util
{
    namespace
    {
        constexpr uint32_t ProtocolMagic = 0x54454e53;
        constexpr uint32_t ProtocolVersion = 2;
        constexpr uint32_t MaxMessageSize = 4 * 1024 * 1024;
        constexpr size_t MaxBufferedBytes = 16 * 1024 * 1024;
        constexpr auto ConnectTimeout = std::chrono::seconds(60);
        constexpr auto ConnectRetryInterval = std::chrono::milliseconds(500);
        constexpr int ConnectAttemptMilliseconds = 100;

        enum MessageType : uint8_t
        {
            Hello,
            Welcome,
            Spawn,
            Owner,
            Despawn,
            State,
            Effect
        };

        components::NetworkComponent* FindNetworkComponent(ecs::World& world, const ecs::Id& entity)
        {
            const auto component = components::NetworkComponent::GetComponentId();
            if (!world.HasComponent(entity, component))
            {
                return nullptr;
            }
            return static_cast<components::NetworkComponent*>(world.GetComponent(entity, component));
        }
    }

    bool NetworkUtil::Connect(Session* session, const ConnectionSettings& settings)
    {
        if (!SPARK_VERIFY(session->role == NetworkRole::Offline, "NetworkUtil::Connect - Already connected") ||
            !SPARK_VERIFY(settings.role != NetworkRole::Offline))
        {
            return false;
        }

        session->settings = settings;
        if (settings.role == NetworkRole::Server)
        {
            session->listener = Socket::Listen(settings.address, settings.port);
            if (!session->listener.IsOpen())
            {
                debug::Log::Error("Network: could not listen on {}:{}", settings.address, settings.port);
                return false;
            }
            session->localPeer = ServerPeer;
            debug::Log::Info("Network: hosting on {}:{}", settings.address, settings.port);
        }
        else
        {
            session->localPeer = InvalidPeer;
            session->nextConnectAttempt = std::chrono::steady_clock::now();
            session->connectDeadline = session->nextConnectAttempt + ConnectTimeout;
            debug::Log::Info("Network: connecting to {}:{}", settings.address, settings.port);
        }

        session->role = settings.role;
        return true;
    }

    void NetworkUtil::Disconnect(Session* session)
    {
        if (session->role == NetworkRole::Offline)
        {
            return;
        }

        debug::Log::Info("Network: disconnected");
        Close(session);
    }

    void NetworkUtil::Close(Session* session)
    {
        if (session->role == NetworkRole::Client)
        {
            for (const auto& [netId, replica] : session->replicas)
            {
                session->orphans.push_back(replica.entity);
            }
        }

        session->role = NetworkRole::Offline;
        session->listener.Close();
        session->peers.clear();
        session->newPeers.clear();
        session->replicas.clear();
        session->owners.clear();
        session->pendingEffects.clear();
        session->localPeer = ServerPeer;
        session->nextPeer = 1;
        session->nextNetId = 1;
    }

    bool NetworkUtil::IsConnected(const Session* session)
    {
        if (session->role == NetworkRole::Server)
        {
            return true;
        }
        return session->role == NetworkRole::Client && session->localPeer != InvalidPeer;
    }

    bool NetworkUtil::HasAuthority(const Session* session)
    {
        return session->role != NetworkRole::Client;
    }

    bool NetworkUtil::IsLocallyOwned(const Session* session, const ecs::Id& entity)
    {
        return GetOwner(session, entity) == session->localPeer;
    }

    PeerId NetworkUtil::GetOwner(const Session* session, const ecs::Id& entity)
    {
        const auto it = session->owners.find(entity.id);
        return it != session->owners.end() ? it->second : ServerPeer;
    }

    void NetworkUtil::SetOwner(Session* session, ecs::World& world, const ecs::Id& entity, const PeerId owner)
    {
        if (!SPARK_VERIFY(session->role == NetworkRole::Server) || !SPARK_VERIFY(entity.HasFlag(ecs::IdFlags::Replicated)))
        {
            return;
        }

        world.ProcessAllPending();
        if (!FindNetworkComponent(world, entity))
        {
            world.AddComponent<components::NetworkComponent>(entity);
            world.ProcessAllPending();
        }
        FindNetworkComponent(world, entity)->ownerPeer = owner;
        for (const auto& part : GetTree(world, entity))
        {
            session->owners[part.id] = owner;
        }
    }

    std::vector<ecs::Id> NetworkUtil::GetEntitiesOwnedBy(const Session* session, const PeerId owner)
    {
        std::vector<ecs::Id> entities;
        for (const auto& [netId, replica] : session->replicas)
        {
            if (replica.owner == owner)
            {
                entities.push_back(replica.entity);
            }
        }
        return entities;
    }

    void NetworkUtil::SpawnParticleSystem(Session* session,
                                          ecs::World& world,
                                          const std::string& path,
                                          const math::Vec3& pos,
                                          const math::Vec3& forward)
    {
        particles::util::SpawnParticleSystem(world.GetDefaultScene(), path, pos, forward);

        if (session->role == NetworkRole::Server)
        {
            const auto guard = std::lock_guard(session->pendingEffectsMutex);
            session->pendingEffects.push_back({ path, pos, forward });
        }
    }

    void NetworkUtil::Receive(ecs::World& world)
    {
        auto* session = world.GetSingletonComponent<Session>();
        const bool hadOrphans = !session->orphans.empty();
        for (const auto& entity : session->orphans)
        {
            if (world.IsAlive(entity))
            {
                world.DestroyEntity(entity);
            }
        }
        session->orphans.clear();

        if (session->role == NetworkRole::Offline)
        {
            if (hadOrphans)
            {
                world.ProcessAllPending();
                world.RefreshTransformParents();
            }
            return;
        }

        world.ProcessAllPending();
        if (session->role == NetworkRole::Server)
        {
            AcceptPeers(session);
        }
        else if (session->peers.empty())
        {
            ConnectToServer(session);
        }

        for (const auto& peer : session->peers)
        {
            ReadPeer(session, world, *peer);
        }
        RemoveFailedPeers(session);

        // Run after the peers have been read, as a callback may call Disconnect.
        for (const auto id : std::exchange(session->newPeers, {}))
        {
            if (session->onPeerConnected)
            {
                session->onPeerConnected(id);
            }
        }
        world.ProcessAllPending();
        world.RefreshTransformParents();
    }

    void NetworkUtil::Send(ecs::World& world)
    {
        auto* session = world.GetSingletonComponent<Session>();
        if (session->role == NetworkRole::Offline)
        {
            return;
        }

        world.ProcessAllPending();
        if (session->role == NetworkRole::Server)
        {
            AttachNetworkComponents(world);
            SendServerState(session, world);
        }
        else
        {
            SendClientState(session, world);
        }
        UpdateOwnership(session, world);
        FlushPeers(session);
        RemoveFailedPeers(session);
    }

    void NetworkUtil::AcceptPeers(Session* session)
    {
        while (session->listener.IsOpen() && session->listener.WaitReadable(0))
        {
            auto socket = session->listener.Accept();
            if (!socket.IsOpen())
            {
                return;
            }
            socket.SetNonBlocking();
            auto peer = std::make_unique<Peer>();
            peer->socket = std::move(socket);
            peer->id = session->nextPeer++;
            session->peers.push_back(std::move(peer));
        }
    }

    void NetworkUtil::ConnectToServer(Session* session)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now > session->connectDeadline)
        {
            debug::Log::Error("Network: gave up connecting to {}:{}", session->settings.address, session->settings.port);
            Close(session);
            return;
        }
        if (now < session->nextConnectAttempt)
        {
            return;
        }
        session->nextConnectAttempt = now + ConnectRetryInterval;

        auto socket = Socket::Connect(session->settings.address, session->settings.port, ConnectAttemptMilliseconds);
        if (!socket.IsOpen())
        {
            return;
        }
        socket.SetNonBlocking();

        auto peer = std::make_unique<Peer>();
        peer->socket = std::move(socket);
        peer->id = ServerPeer;

        Writer writer;
        writer.Value(ProtocolMagic);
        writer.Value(ProtocolVersion);
        QueueMessage(*peer, Hello, writer.Data());
        session->peers.push_back(std::move(peer));
    }

    void NetworkUtil::ReadPeer(Session* session, ecs::World& world, Peer& peer)
    {
        std::array<std::byte, 16 * 1024> chunk;
        while (!peer.failed)
        {
            const auto received = peer.socket.ReceiveSome(chunk.data(), chunk.size());
            if (received == 0)
            {
                break;
            }
            if (received < 0)
            {
                peer.failed = true;
                break;
            }
            peer.incoming.insert(peer.incoming.end(), chunk.begin(), chunk.begin() + received);
            if (peer.incoming.size() > MaxBufferedBytes)
            {
                break;
            }
        }

        // Messages that arrived before the connection dropped are still handled.
        size_t offset = 0;
        while (peer.incoming.size() - offset >= sizeof(uint32_t) + sizeof(uint8_t))
        {
            Reader header(std::span(peer.incoming).subspan(offset));
            uint32_t size = 0;
            uint8_t type = 0;
            header.Value(size);
            header.Value(type);
            if (size > MaxMessageSize)
            {
                peer.failed = true;
                break;
            }
            if (header.Remaining() < size)
            {
                break;
            }

            constexpr size_t HeaderSize = sizeof(uint32_t) + sizeof(uint8_t);
            Reader payload(std::span(peer.incoming).subspan(offset + HeaderSize, size));
            offset += HeaderSize + size;
            if (!HandleMessage(session, world, peer, type, payload))
            {
                debug::Log::Error("Network: rejected message of type {} from peer {}", static_cast<int>(type), peer.id);
                peer.failed = true;
                break;
            }
        }
        peer.incoming.erase(peer.incoming.begin(), peer.incoming.begin() + std::min(offset, peer.incoming.size()));
    }

    bool NetworkUtil::HandleMessage(Session* session, ecs::World& world, Peer& peer, const uint8_t type, Reader& reader)
    {
        if (session->role == NetworkRole::Server)
        {
            if (type == State && peer.ready)
            {
                return HandleState(session, world, peer, reader);
            }

            uint32_t magic = 0;
            uint32_t version = 0;
            if (type != Hello || peer.ready || !reader.Value(magic) || !reader.Value(version) ||
                magic != ProtocolMagic || version != ProtocolVersion)
            {
                return false;
            }

            Writer welcome;
            welcome.Value(peer.id);
            QueueMessage(peer, Welcome, welcome.Data());

            // Existing replicas are sent as the other peers last saw them, later changes follow as deltas.
            for (const auto& [netId, replica] : session->replicas)
            {
                Writer spawn;
                spawn.Value(netId);
                spawn.Value(replica.owner);
                spawn.String(replica.prefab);
                QueueMessage(peer, Spawn, spawn.Data());

                Writer state;
                state.Value(netId);
                state.Value(static_cast<uint32_t>(replica.members.size()));
                for (const auto& [key, member] : replica.members)
                {
                    const auto& [index, component, name] = key;
                    state.Value(index);
                    state.String(component);
                    state.String(name);
                    state.Value(static_cast<uint32_t>(member.data.size()));
                    state.Bytes(member.data.data(), member.data.size());
                }
                QueueMessage(peer, State, state.Data());
            }

            peer.ready = true;
            debug::Log::Info("Network: peer {} connected", peer.id);
            session->newPeers.push_back(peer.id);
            return true;
        }

        switch (type)
        {
            case Welcome:
            {
                PeerId id = InvalidPeer;
                if (peer.ready || !reader.Value(id))
                {
                    return false;
                }
                session->localPeer = id;
                peer.ready = true;
                debug::Log::Info("Network: connected as peer {}", id);
                return true;
            }
            case Spawn:
                return peer.ready && HandleSpawn(session, world, reader);
            case Owner:
            {
                uint32_t netId = 0;
                PeerId owner = ServerPeer;
                if (!reader.Value(netId) || !reader.Value(owner))
                {
                    return false;
                }
                if (const auto it = session->replicas.find(netId); it != session->replicas.end())
                {
                    it->second.owner = owner;
                    UpdateOwnership(session, world);
                }
                return true;
            }
            case Despawn:
            {
                uint32_t netId = 0;
                if (!reader.Value(netId))
                {
                    return false;
                }
                if (const auto it = session->replicas.find(netId); it != session->replicas.end())
                {
                    if (world.IsAlive(it->second.entity))
                    {
                        world.DestroyEntity(it->second.entity);
                        world.ProcessAllPending();
                    }
                    session->replicas.erase(it);
                }
                return true;
            }
            case Effect:
            {
                ParticleEffect effect;
                if (!peer.ready || !reader.String(effect.path) || !reader.Value(effect.pos.x) || !reader.Value(effect.pos.y) ||
                    !reader.Value(effect.pos.z) || !reader.Value(effect.forward.x) || !reader.Value(effect.forward.y) ||
                    !reader.Value(effect.forward.z) || !io::VFS::Get().Exists(effect.path))
                {
                    return false;
                }
                particles::util::SpawnParticleSystem(world.GetDefaultScene(), effect.path, effect.pos, effect.forward);
                return true;
            }
            case State:
                return peer.ready && HandleState(session, world, peer, reader);
            default:
                return false;
        }
    }

    bool NetworkUtil::HandleSpawn(Session* session, ecs::World& world, Reader& reader)
    {
        uint32_t netId = 0;
        PeerId owner = ServerPeer;
        std::string path;
        if (!reader.Value(netId) || !reader.Value(owner) || !reader.String(path) || session->replicas.contains(netId) ||
            !io::VFS::Get().Exists(path))
        {
            return false;
        }

        const auto prefab = asset::AssetManager::Get()->GetAsset<ecs::Prefab>(path);
        if (!prefab)
        {
            return false;
        }

        const auto entity = world.InstantiatePrefab(world.GetDefaultScene(), prefab).GetEntity();
        world.ProcessAllPending();
        // The server's copy of the prefab is replicated, so the assets differ.
        if (!entity.HasFlag(ecs::IdFlags::Replicated))
        {
            world.DestroyEntity(entity);
            world.ProcessAllPending();
            return false;
        }
        if (!FindNetworkComponent(world, entity))
        {
            world.AddComponent<components::NetworkComponent>(entity);
            world.ProcessAllPending();
        }
        auto* component = FindNetworkComponent(world, entity);
        component->netId = netId;
        component->ownerPeer = owner;

        Replica replica = { .entity = entity, .owner = owner, .prefab = path, .members = {} };
        session->replicas.emplace(netId, std::move(replica));
        UpdateOwnership(session, world);
        return true;
    }

    bool NetworkUtil::HandleState(Session* session, ecs::World& world, const Peer& peer, Reader& reader)
    {
        uint32_t netId = 0;
        uint32_t count = 0;
        if (!reader.Value(netId) || !reader.Value(count) || count > reader.Remaining())
        {
            return false;
        }

        // The entity may have been destroyed while the message was in flight.
        const auto it = session->replicas.find(netId);
        if (it == session->replicas.end() || !world.IsAlive(it->second.entity))
        {
            return true;
        }

        auto& replica = it->second;
        const bool fromClient = session->role == NetworkRole::Server;
        if (fromClient && replica.owner != peer.id)
        {
            return true;
        }

        const auto tree = GetTree(world, replica.entity);
        for (uint32_t i = 0; i < count; ++i)
        {
            uint16_t index = 0;
            std::string componentName;
            std::string memberName;
            std::vector<std::byte> data;
            uint32_t size = 0;
            if (!reader.Value(index) || !reader.String(componentName) || !reader.String(memberName) ||
                !reader.Value(size) || size > reader.Remaining())
            {
                return false;
            }
            data.resize(size);
            reader.Bytes(data.data(), size);
            if (index >= tree.size())
            {
                continue;
            }

            for (const auto& componentId : world.GetComponentIds(tree[index]))
            {
                auto* component = static_cast<ecs::Component*>(world.GetComponent(tree[index], componentId));
                auto* type = static_cast<reflect::Class*>(component->GetReflectType());
                if (type->name != componentName)
                {
                    continue;
                }

                const auto* member = type->GetMember(memberName);
                if (!member || !member->replicated || (fromClient && !member->ownerAuthority))
                {
                    return false;
                }
                Reader value(data);
                if (!ReadReflected(value, member->type, member->get(component)))
                {
                    return false;
                }
                // The owner's own value is what it compares against when deciding what to send back.
                if (!fromClient && member->ownerAuthority && replica.owner == session->localPeer)
                {
                    replica.members[{ index, componentName, memberName }] = { data, true };
                }
                break;
            }
        }
        return true;
    }

    std::vector<ecs::Id> NetworkUtil::GetTree(ecs::World& world, const ecs::Id& root)
    {
        std::vector<ecs::Id> tree = { root };
        for (size_t i = 0; i < tree.size(); ++i)
        {
            if (world.HasComponent<ecs::components::ParentComponent>(tree[i]))
            {
                const auto& children = world.GetChildren(tree[i]);
                tree.insert(tree.end(), children.begin(), children.end());
            }
        }
        return tree;
    }

    std::vector<std::pair<MemberKey, MemberState>> NetworkUtil::CaptureMembers(ecs::World& world, const ecs::Id& root)
    {
        std::vector<std::pair<MemberKey, MemberState>> members;
        const auto tree = GetTree(world, root);
        for (size_t index = 0; index < tree.size(); ++index)
        {
            for (const auto& componentId : world.GetComponentIds(tree[index]))
            {
                auto* component = static_cast<ecs::Component*>(world.GetComponent(tree[index], componentId));
                const auto* type = static_cast<reflect::Class*>(component->GetReflectType());
                for (const auto& member : type->members)
                {
                    if (!member.replicated)
                    {
                        continue;
                    }

                    Writer writer;
                    if (!SPARK_VERIFY(WriteReflected(writer, member.type, member.get(component)), "Type of a replicated member is not supported"))
                    {
                        continue;
                    }
                    members.push_back({ { static_cast<uint16_t>(index), type->name, member.name },
                                        { writer.Data(), member.ownerAuthority } });
                }
            }
        }
        return members;
    }

    void NetworkUtil::AttachNetworkComponents(ecs::World& world)
    {
        bool added = false;
        for (const auto& [path, entity] : world.GetPrefabInstances())
        {
            if (entity.HasFlag(ecs::IdFlags::Replicated) && !FindNetworkComponent(world, entity))
            {
                world.AddComponent<components::NetworkComponent>(entity);
                added = true;
            }
        }
        if (added)
        {
            world.ProcessAllPending();
        }
    }

    void NetworkUtil::SendServerState(Session* session, ecs::World& world)
    {
        const auto broadcast = [session](const uint8_t type, const Writer& writer)
        {
            for (const auto& peer : session->peers)
            {
                if (peer->ready)
                {
                    QueueMessage(*peer, type, writer.Data());
                }
            }
        };

        std::unordered_set<uint32_t> alive;
        for (const auto& [path, entity] : world.GetPrefabInstances())
        {
            auto* component = FindNetworkComponent(world, entity);
            if (!component || !entity.HasFlag(ecs::IdFlags::Replicated))
            {
                continue;
            }

            if (component->netId == 0)
            {
                component->netId = session->nextNetId++;
                session->replicas[component->netId] = { .entity = entity, .owner = component->ownerPeer, .prefab = path, .members = {} };
                Writer spawn;
                spawn.Value(component->netId);
                spawn.Value(component->ownerPeer);
                spawn.String(path);
                broadcast(Spawn, spawn);
            }

            const auto it = session->replicas.find(component->netId);
            if (it == session->replicas.end())
            {
                // Left over from an earlier session.
                component->netId = 0;
                continue;
            }
            auto& replica = it->second;
            alive.insert(component->netId);

            if (replica.owner != component->ownerPeer)
            {
                replica.owner = component->ownerPeer;
                Writer owner;
                owner.Value(component->netId);
                owner.Value(replica.owner);
                broadcast(Owner, owner);
            }

            std::vector<std::pair<MemberKey, MemberState>> changed;
            for (auto& [key, state] : CaptureMembers(world, entity))
            {
                const auto previous = replica.members.find(key);
                if (previous == replica.members.end() || previous->second.data != state.data)
                {
                    replica.members[key] = state;
                    changed.emplace_back(key, std::move(state));
                }
            }

            for (const auto& peer : session->peers)
            {
                if (!peer->ready)
                {
                    continue;
                }

                Writer body;
                uint32_t count = 0;
                for (const auto& [key, state] : changed)
                {
                    // The owner is the source of these, echoing them back would overwrite newer values.
                    if (state.ownerAuthority && replica.owner == peer->id)
                    {
                        continue;
                    }
                    const auto& [index, componentName, memberName] = key;
                    body.Value(index);
                    body.String(componentName);
                    body.String(memberName);
                    body.Value(static_cast<uint32_t>(state.data.size()));
                    body.Bytes(state.data.data(), state.data.size());
                    ++count;
                }
                if (count > 0)
                {
                    Writer message;
                    message.Value(component->netId);
                    message.Value(count);
                    message.Bytes(body.Data().data(), body.Data().size());
                    QueueMessage(*peer, State, message.Data());
                }
            }
        }

        for (auto it = session->replicas.begin(); it != session->replicas.end();)
        {
            if (alive.contains(it->first))
            {
                ++it;
                continue;
            }
            Writer despawn;
            despawn.Value(it->first);
            broadcast(Despawn, despawn);
            it = session->replicas.erase(it);
        }

        const auto guard = std::lock_guard(session->pendingEffectsMutex);
        for (const auto& effect : session->pendingEffects)
        {
            Writer message;
            message.String(effect.path);
            for (const float value : { effect.pos.x, effect.pos.y, effect.pos.z, effect.forward.x, effect.forward.y, effect.forward.z })
            {
                message.Value(value);
            }
            broadcast(Effect, message);
        }
        session->pendingEffects.clear();
    }

    void NetworkUtil::SendClientState(Session* session, ecs::World& world)
    {
        // Instances that did not come from the server, for example those placed in a map, are replaced by its own.
        bool destroyed = false;
        for (const auto& [path, entity] : world.GetPrefabInstances())
        {
            const auto* component = FindNetworkComponent(world, entity);
            const bool fromServer = component && session->replicas.contains(component->netId) &&
                                    session->replicas.at(component->netId).entity == entity;
            if (!fromServer && entity.HasFlag(ecs::IdFlags::Replicated))
            {
                world.DestroyEntity(entity);
                destroyed = true;
            }
        }
        if (destroyed)
        {
            world.ProcessAllPending();
        }

        if (session->peers.empty() || !session->peers.front()->ready)
        {
            return;
        }

        for (auto& [netId, replica] : session->replicas)
        {
            if (replica.owner != session->localPeer || !world.IsAlive(replica.entity))
            {
                continue;
            }

            Writer body;
            uint32_t count = 0;
            for (auto& [key, state] : CaptureMembers(world, replica.entity))
            {
                if (!state.ownerAuthority)
                {
                    continue;
                }
                auto& previous = replica.members[key];
                if (previous.data == state.data)
                {
                    continue;
                }
                const auto& [index, componentName, memberName] = key;
                body.Value(index);
                body.String(componentName);
                body.String(memberName);
                body.Value(static_cast<uint32_t>(state.data.size()));
                body.Bytes(state.data.data(), state.data.size());
                previous = std::move(state);
                ++count;
            }
            if (count > 0)
            {
                Writer message;
                message.Value(netId);
                message.Value(count);
                message.Bytes(body.Data().data(), body.Data().size());
                QueueMessage(*session->peers.front(), State, message.Data());
            }
        }
    }

    void NetworkUtil::UpdateOwnership(Session* session, ecs::World& world)
    {
        session->owners.clear();
        for (const auto& [netId, replica] : session->replicas)
        {
            if (!world.IsAlive(replica.entity))
            {
                continue;
            }
            for (const auto& entity : GetTree(world, replica.entity))
            {
                session->owners[entity.id] = replica.owner;
            }
        }
    }

    void NetworkUtil::QueueMessage(Peer& peer, const uint8_t type, const std::span<const std::byte> payload)
    {
        Writer header;
        header.Value(static_cast<uint32_t>(payload.size()));
        header.Value(type);
        peer.outgoing.insert(peer.outgoing.end(), header.Data().begin(), header.Data().end());
        peer.outgoing.insert(peer.outgoing.end(), payload.begin(), payload.end());
    }

    void NetworkUtil::FlushPeers(Session* session)
    {
        for (const auto& peer : session->peers)
        {
            size_t offset = 0;
            while (!peer->failed && offset < peer->outgoing.size())
            {
                const auto sent = peer->socket.SendSome(peer->outgoing.data() + offset, peer->outgoing.size() - offset);
                if (sent == 0)
                {
                    break;
                }
                if (sent < 0)
                {
                    peer->failed = true;
                    break;
                }
                offset += static_cast<size_t>(sent);
            }
            peer->outgoing.erase(peer->outgoing.begin(), peer->outgoing.begin() + offset);
            if (peer->outgoing.size() > MaxBufferedBytes)
            {
                peer->failed = true;
            }
        }
    }

    void NetworkUtil::RemoveFailedPeers(Session* session)
    {
        std::vector<PeerId> lost;
        std::erase_if(session->peers, [&lost](const std::unique_ptr<Peer>& peer)
        {
            if (!peer->failed)
            {
                return false;
            }
            if (peer->ready)
            {
                lost.push_back(peer->id);
            }
            return true;
        });

        for (const auto id : lost)
        {
            if (session->role == NetworkRole::Client)
            {
                debug::Log::Info("Network: lost connection to the server");
                Close(session);
                return;
            }

            debug::Log::Info("Network: peer {} disconnected", id);
            if (session->onPeerDisconnected)
            {
                session->onPeerDisconnected(id);
            }
        }
    }
}
