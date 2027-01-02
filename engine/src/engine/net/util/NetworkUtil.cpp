#include "spark.h"

#include "NetworkUtil.h"

#include "SimulationUtil.h"
#include "engine/Application.h"

#include "engine/net/NetSerialization.h"
#include "engine/net/components/NetworkComponent.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/asset/AssetManager.h"
#include "engine/ecs/Prefab.h"
#include "engine/ecs/World.h"
#include "engine/ecs/components/ParentComponent.h"
#include "engine/io/VFS.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/reflect/Reflect.h"

namespace se::net::util
{
    namespace
    {
        constexpr uint32_t ProtocolMagic = 0x54454e53;
        constexpr uint32_t ProtocolVersion = 9;
        constexpr size_t MaxQueuedInputs = 1024;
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
            Tick,
            Input,
            Ack,
            Singleton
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

    static std::vector<std::byte> SingletonMessage(const MemberName& name, const std::vector<std::byte>& data)
    {
        Writer writer;
        writer.String(name.first);
        writer.String(name.second);
        writer.Value(static_cast<uint32_t>(data.size()));
        writer.Bytes(data.data(), data.size());
        return writer.Data();
    }

    void NetworkUtil::DropStaleReplicas(Session* session, const ecs::World& world)
    {
        for (auto& [netId, replica] : session->replicas)
        {
            if (replica.entity != ecs::InvalidEntity && !world.IsAlive(replica.entity))
            {
                replica.entity = ecs::InvalidEntity;
            }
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
        DropStaleReplicas(session, *Application::Get()->GetWorld());
        if (session->role == NetworkRole::Client)
        {
            for (const auto& [netId, replica] : session->replicas)
            {
                session->orphans.push_back(replica.entity);
            }
            const auto* world = Application::Get()->GetWorld();
            for (const auto& spawn : session->simulation.predictedSpawns)
            {
                if (!spawn.confirmed && world->IsAlive(spawn.entity))
                {
                    session->orphans.push_back(spawn.entity);
                }
            }
        }

        session->role = NetworkRole::Offline;
        session->listener.Close();
        session->peers.clear();
        session->newPeers.clear();
        session->replicas.clear();
        session->owners.clear();
        session->singletons.clear();
        SimulationUtil::Reset(session);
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

    bool NetworkUtil::HasAuthority(const Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity)
    {
        return SimulationUtil::CanSimulate(session, updateData, entity);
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

        if (!FindNetworkComponent(world, entity))
        {
            world.AddComponent<components::NetworkComponent>(entity);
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

    std::vector<std::byte> NetworkUtil::Describe(ecs::World& world, const ecs::Id& root)
    {
        const auto tree = GetTree(world, root);
        Writer writer;
        writer.Value(static_cast<uint16_t>(tree.size()));
        for (const auto& entity : tree)
        {
            const auto parent = std::ranges::find(tree, world.GetParent(entity));
            writer.Value(static_cast<uint16_t>(parent != tree.end() ? std::distance(tree.begin(), parent) : 0));

            std::vector<std::pair<reflect::Class*, void*>> parts;
            for (const auto& componentId : world.GetComponentIds(entity))
            {
                if (componentId == ecs::components::RootComponent::GetComponentId() ||
                    componentId == ecs::components::ParentComponent::GetComponentId() ||
                    componentId == components::NetworkComponent::GetComponentId())
                {
                    continue;
                }
                auto* component = static_cast<ecs::Component*>(world.GetComponent(entity, componentId));
                parts.emplace_back(static_cast<reflect::Class*>(component->GetReflectType()), component);
            }

            writer.Value(static_cast<uint16_t>(parts.size()));
            for (const auto& [type, component] : parts)
            {
                std::vector<std::pair<const char*, std::vector<std::byte>>> members;
                for (const auto& member : type->members)
                {
                    Writer value;
                    if ((member.serialized || member.replicated) && WriteReflected(value, member.type, member.get(component)))
                    {
                        members.emplace_back(member.name, value.Data());
                    }
                }

                writer.String(type->name);
                writer.Value(static_cast<uint16_t>(members.size()));
                for (const auto& [name, data] : members)
                {
                    writer.String(name);
                    writer.Value(static_cast<uint32_t>(data.size()));
                    writer.Bytes(data.data(), data.size());
                }
            }
        }
        return writer.Data();
    }

    std::optional<ecs::Id> NetworkUtil::Create(ecs::World& world, const std::span<const std::byte> description)
    {
        Reader reader(description);
        uint16_t entityCount = 0;
        if (!reader.Value(entityCount) || entityCount == 0)
        {
            return std::nullopt;
        }

        std::vector<ecs::Id> tree;
        const auto fail = [&world, &tree]() -> std::optional<ecs::Id>
        {
            for (const auto& entity : tree)
            {
                world.DestroyEntity(entity);
            }
            return std::nullopt;
        };

        for (uint16_t i = 0; i < entityCount; ++i)
        {
            uint16_t parent = 0;
            uint16_t componentCount = 0;
            if (!reader.Value(parent) || (i > 0 && parent >= i) || !reader.Value(componentCount))
            {
                return fail();
            }

            const auto entity = world.CreateEntity(world.GetDefaultScene(), "Replicated Entity");
            tree.push_back(entity);
            if (i > 0)
            {
                world.AddChild(tree[parent], entity);
            }

            for (uint16_t j = 0; j < componentCount; ++j)
            {
                std::string typeName;
                uint16_t memberCount = 0;
                if (!reader.String(typeName) || !reader.Value(memberCount))
                {
                    return fail();
                }

                const auto type = world.FindComponentType(typeName);
                if (!type)
                {
                    return fail();
                }
                void* component = world.AddComponent(entity, type->first, type->second);

                for (uint16_t k = 0; k < memberCount; ++k)
                {
                    std::string memberName;
                    uint32_t size = 0;
                    if (!reader.String(memberName) || !reader.Value(size) || size > reader.Remaining())
                    {
                        return fail();
                    }
                    std::vector<std::byte> data(size);
                    reader.Bytes(data.data(), size);

                    const auto* member = type->second->GetMember(memberName);
                    Reader value(data);
                    if (!member || !(member->serialized || member->replicated) ||
                        !ReadReflected(value, member->type, member->get(component)))
                    {
                        return fail();
                    }
                }
            }
        }

        bits::SetFlag(*tree.front().flags, ecs::IdFlags::Replicated);
        world.ProcessAllPending();
        world.RefreshTransformParents();
        return tree.front();
    }

    void NetworkUtil::QueueSpawn(Peer& peer, const uint32_t netId, const Replica& replica, const SpawnKey& key)
    {
        const bool predictedIt = key.frame != 0 && key.peer == peer.id;
        Writer spawn;
        spawn.Value(netId);
        spawn.Value(replica.owner);
        spawn.String(replica.prefab);
        spawn.Value(predictedIt ? key.frame : uint32_t{ 0 });
        spawn.Value(predictedIt ? key.index : uint16_t{ 0 });
        spawn.Value(predictedIt ? key.system : uint32_t{ 0 });
        spawn.Value(replica.effect);
        spawn.Value(static_cast<uint32_t>(replica.description.size()));
        spawn.Bytes(replica.description.data(), replica.description.size());
        QueueMessage(peer, Spawn, spawn.Data());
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
            RemoveUnpredicted(session, world);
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
        DropStaleReplicas(session, world);
        if (session->role == NetworkRole::Server)
        {
            if (type == Input && peer.ready)
            {
                return HandleInput(peer, reader);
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
                QueueSpawn(peer, netId, replica, {});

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

            for (const auto& [name, data] : session->singletons)
            {
                QueueMessage(peer, Singleton, SingletonMessage(name, data));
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
            case State:
                return peer.ready && HandleState(session, world, peer, reader);
            case Tick:
                return reader.Value(session->simulation.serverTime);
            case Ack:
                return peer.ready && HandleAck(session, world, reader);
            case Singleton:
                return peer.ready && HandleSingleton(world, reader);
            default:
                return false;
        }
    }

    bool NetworkUtil::HandleSpawn(Session* session, ecs::World& world, Reader& reader)
    {
        uint32_t netId = 0;
        PeerId owner = ServerPeer;
        std::string path;
        uint32_t spawnFrame = 0;
        uint16_t spawnIndex = 0;
        uint32_t spawnSystem = 0;
        uint64_t effect = 0;
        uint32_t descriptionSize = 0;
        if (!reader.Value(netId) || !reader.Value(owner) || !reader.String(path) || !reader.Value(spawnFrame) ||
            !reader.Value(spawnIndex) || !reader.Value(spawnSystem) || !reader.Value(effect) || !reader.Value(descriptionSize) || descriptionSize > reader.Remaining() ||
            session->replicas.contains(netId))
        {
            return false;
        }
        std::vector<std::byte> description(descriptionSize);
        reader.Bytes(description.data(), descriptionSize);

        std::shared_ptr<ecs::Prefab> prefab;
        if (!path.empty())
        {
            prefab = io::VFS::Get().Exists(path) ? asset::AssetManager::Get()->GetAsset<ecs::Prefab>(path) : nullptr;
            if (!prefab)
            {
                return false;
            }
        }

        if (effect != 0 && session->simulation.effects.contains(effect))
        {
            session->replicas.emplace(netId, Replica{ .entity = ecs::InvalidEntity, .owner = owner, .prefab = path, .members = {} });
            return true;
        }

        auto& predictions = session->simulation.predictedSpawns;
        const auto predicted = std::ranges::find_if(predictions, [spawnFrame, spawnIndex, spawnSystem](const PredictedSpawn& spawn)
        {
            return spawnFrame != 0 && !spawn.confirmed && spawn.frame == spawnFrame && spawn.system == spawnSystem &&
                   spawn.index == spawnIndex;
        });
        const bool adopted = predicted != predictions.end();
        if (adopted)
        {
            predicted->confirmed = true;
            if (!world.IsAlive(predicted->entity))
            {
                session->replicas.emplace(netId, Replica{ .entity = ecs::InvalidEntity, .owner = owner, .prefab = path, .members = {}, .predicted = true });
                return true;
            }
        }

        ecs::Id entity;
        if (adopted)
        {
            entity = predicted->entity;
        }
        else if (prefab)
        {
            entity = world.InstantiatePrefab(world.GetDefaultScene(), prefab).GetEntity();
        }
        else if (const auto created = Create(world, description))
        {
            entity = *created;
        }
        else
        {
            return false;
        }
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

        Replica replica = { .entity = entity, .owner = owner, .prefab = path, .members = {}, .predicted = adopted };
        session->replicas.emplace(netId, std::move(replica));
        UpdateOwnership(session, world);
        return true;
    }

    bool NetworkUtil::HandleState(Session* session, ecs::World& world, const Peer&, Reader& reader)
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
        const auto tree = GetTree(world, replica.entity);
        const bool local = replica.owner == session->localPeer;
        std::map<uint16_t, std::pair<std::optional<math::Vec3>, std::optional<math::Vec3>>> transforms;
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
                if (!member || !member->replicated)
                {
                    return false;
                }
                if (local && member->predicted)
                {
                    break;
                }
                Reader value(data);
                if (replica.predicted && member->predicted)
                {
                    break;
                }
                if (componentName == "TransformComponent" && (memberName == "pos" || memberName == "rot"))
                {
                    math::Vec3 vector;
                    if (!ReadReflected(value, member->type, &vector))
                    {
                        return false;
                    }
                    (memberName == "pos" ? transforms[index].first : transforms[index].second) = vector;
                    break;
                }
                if (!ReadReflected(value, member->type, member->get(component)))
                {
                    return false;
                }
                break;
            }
        }

        for (const auto& [index, values] : transforms)
        {
            const auto component = ecs::components::TransformComponent::GetComponentId();
            if (!world.HasComponent(tree[index], component))
            {
                continue;
            }

            auto* transform = static_cast<ecs::components::TransformComponent*>(world.GetComponent(tree[index], component));
            auto& samples = session->simulation.samples[{ netId, index }];
            const double time = session->simulation.serverTime;
            TransformSample sample = samples.empty() ? TransformSample{ time, transform->pos, transform->rot } : samples.back();
            if (samples.empty())
            {
                sample.pos = values.first.value_or(sample.pos);
                sample.rot = values.second.value_or(sample.rot);
                transform->pos = sample.pos;
                transform->rot = sample.rot;
            }
            else if (const double tick = Application::Get()->GetTickInterval(); time - sample.time > tick * 1.5)
            {
                sample.time = time - tick;
                samples.push_back(sample);
            }
            sample.time = time;
            sample.pos = values.first.value_or(sample.pos);
            sample.rot = values.second.value_or(sample.rot);
            if (!samples.empty() && samples.back().time >= time)
            {
                samples.back() = sample;
            }
            else
            {
                samples.push_back(sample);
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
                                        { writer.Data(), member.ownerAuthority, member.predicted } });
                }
            }
        }
        return members;
    }

    void NetworkUtil::AttachNetworkComponents(ecs::World& world)
    {
        bool added = false;
        for (const auto& [path, entity] : world.GetReplicatedEntities())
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

        Writer tick;
        tick.Value(session->simulation.time);
        broadcast(Tick, tick);

        std::unordered_set<uint32_t> alive;
        for (const auto& [path, entity] : world.GetReplicatedEntities())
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
                SpawnKey key;
                if (const auto it = session->simulation.spawnKeys.find(entity.id); it != session->simulation.spawnKeys.end())
                {
                    key = it->second;
                    session->simulation.spawnKeys.erase(it);
                }
                session->replicas[component->netId].spawnKey = key;
                if (const auto it = session->simulation.effectKeys.find(entity.id); it != session->simulation.effectKeys.end())
                {
                    session->replicas[component->netId].effect = it->second;
                    session->simulation.effectKeys.erase(it);
                }
                if (path.empty())
                {
                    session->replicas[component->netId].description = Describe(world, entity);
                }
                for (const auto& peer : session->peers)
                {
                    if (peer->ready)
                    {
                        QueueSpawn(*peer, component->netId, session->replicas[component->netId], key);
                    }
                }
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
                    if ((state.ownerAuthority || state.predicted) && replica.owner == peer->id)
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

        session->simulation.spawnKeys.clear();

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

        SendSingletons(session, world);

        // Clients rely on acks being queued after the state updates of the same frame.
        for (const auto& peer : session->peers)
        {
            if (peer->ready)
            {
                SendAck(session, *peer);
            }
        }

    }

    void NetworkUtil::SendSingletons(Session* session, const ecs::World& world)
    {
        for (auto* component : world.GetSingletonComponents())
        {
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

                const MemberName name = { type->name, member.name };
                const auto previous = session->singletons.find(name);
                if (previous != session->singletons.end() && previous->second == writer.Data())
                {
                    continue;
                }
                session->singletons[name] = writer.Data();

                const auto message = SingletonMessage(name, writer.Data());
                for (const auto& peer : session->peers)
                {
                    if (peer->ready)
                    {
                        QueueMessage(*peer, Singleton, message);
                    }
                }
            }
        }
    }

    bool NetworkUtil::HandleSingleton(const ecs::World& world, Reader& reader)
    {
        MemberName name;
        uint32_t size = 0;
        if (!reader.String(name.first) || !reader.String(name.second) || !reader.Value(size) || size > reader.Remaining())
        {
            return false;
        }
        std::vector<std::byte> data(size);
        reader.Bytes(data.data(), size);

        for (auto* component : world.GetSingletonComponents())
        {
            auto* type = static_cast<reflect::Class*>(component->GetReflectType());
            if (type->name != name.first)
            {
                continue;
            }

            const auto* member = type->GetMember(name.second);
            Reader value(data);
            return member && member->replicated && ReadReflected(value, member->type, member->get(component));
        }
        return true;
    }

    void NetworkUtil::RemoveUnpredicted(Session* session, ecs::World& world)
    {
        auto& predictions = session->simulation.predictedSpawns;

        // Instances that did not come from the server, for example those placed in a map, are replaced by its own.
        bool destroyed = false;
        for (const auto& [path, entity] : world.GetReplicatedEntities())
        {
            const auto* component = FindNetworkComponent(world, entity);
            const bool fromServer = component && session->replicas.contains(component->netId) &&
                                    session->replicas.at(component->netId).entity == entity;
            const bool predicted = std::ranges::any_of(predictions, [&world, &entity](const PredictedSpawn& spawn)
            {
                return spawn.entity == entity && world.IsAlive(spawn.entity);
            });
            if (!fromServer && !predicted && entity.HasFlag(ecs::IdFlags::Replicated))
            {
                world.DestroyEntity(entity);
                destroyed = true;
            }
        }
        if (destroyed)
        {
            world.ProcessAllPending();
        }
    }

    void NetworkUtil::SendInput(Session* session, ecs::World& world, const FrameRecord& record)
    {
        if (session->peers.empty() || !session->peers.front()->ready)
        {
            return;
        }
        DropStaleReplicas(session, world);

        Writer body;
        uint32_t count = 0;
        for (const auto& [netId, replica] : session->replicas)
        {
            if (replica.owner != session->localPeer || !world.IsAlive(replica.entity))
            {
                continue;
            }

            const auto tree = GetTree(world, replica.entity);
            for (size_t index = 0; index < tree.size(); ++index)
            {
                const auto inputs = record.inputs.find(tree[index].id);
                if (inputs == record.inputs.end())
                {
                    continue;
                }

                for (const auto& [name, data] : inputs->second)
                {
                    body.Value(netId);
                    body.Value(static_cast<uint16_t>(index));
                    body.String(name.first);
                    body.String(name.second);
                    body.Value(static_cast<uint32_t>(data.size()));
                    body.Bytes(data.data(), data.size());
                    ++count;
                }
            }
        }

        Writer message;
        message.Value(record.frame);
        message.Value(record.deltaTime);
        message.Value(record.viewTime);
        message.Value(count);
        message.Bytes(body.Data().data(), body.Data().size());
        QueueMessage(*session->peers.front(), Input, message.Data());
    }

    bool NetworkUtil::HandleInput(Peer& peer, Reader& reader)
    {
        InputFrame frame;
        uint32_t count = 0;
        if (!reader.Value(frame.frame) || !reader.Value(frame.deltaTime) || !reader.Value(frame.viewTime) || !reader.Value(count) ||
            count > reader.Remaining() || !std::isfinite(frame.viewTime) || !std::isfinite(frame.deltaTime) || frame.deltaTime < 0.f || frame.deltaTime > 0.25f)
        {
            return false;
        }

        for (uint32_t i = 0; i < count; ++i)
        {
            InputValue value;
            uint32_t size = 0;
            if (!reader.Value(value.netId) || !reader.Value(value.index) || !reader.String(value.name.first) ||
                !reader.String(value.name.second) || !reader.Value(size) || size > reader.Remaining())
            {
                return false;
            }
            value.data.resize(size);
            reader.Bytes(value.data.data(), size);
            frame.values.push_back(std::move(value));
        }

        peer.inputs.push_back(std::move(frame));
        if (peer.inputs.size() > MaxQueuedInputs)
        {
            peer.inputs.pop_front();
        }
        return true;
    }

    void NetworkUtil::ApplyInput(Session* session, ecs::World& world, const PeerId peer, const InputFrame& frame)
    {
        for (const auto& value : frame.values)
        {
            const auto replica = session->replicas.find(value.netId);
            if (replica == session->replicas.end() || replica->second.owner != peer || !world.IsAlive(replica->second.entity))
            {
                continue;
            }

            const auto tree = GetTree(world, replica->second.entity);
            if (value.index >= tree.size())
            {
                continue;
            }

            for (const auto& componentId : world.GetComponentIds(tree[value.index]))
            {
                auto* component = static_cast<ecs::Component*>(world.GetComponent(tree[value.index], componentId));
                auto* type = static_cast<reflect::Class*>(component->GetReflectType());
                if (type->name != value.name.first)
                {
                    continue;
                }

                // Only inputs may be set by a client.
                const auto* member = type->GetMember(value.name.second);
                if (member && member->ownerAuthority)
                {
                    Reader data(value.data);
                    ReadReflected(data, member->type, member->get(component));
                }
                break;
            }
        }
    }

    void NetworkUtil::SendAck(Session* session, Peer& peer)
    {
        Writer body;
        uint32_t count = 0;
        bool newReplica = false;
        for (const auto& [netId, replica] : session->replicas)
        {
            if (replica.owner != peer.id)
            {
                continue;
            }

            newReplica |= peer.syncedReplicas.insert(netId).second;
            for (const auto& [key, state] : replica.members)
            {
                if (!state.predicted)
                {
                    continue;
                }
                const auto& [index, componentName, memberName] = key;
                body.Value(netId);
                body.Value(index);
                body.String(componentName);
                body.String(memberName);
                body.Value(static_cast<uint32_t>(state.data.size()));
                body.Bytes(state.data.data(), state.data.size());
                ++count;
            }
        }

        if (count == 0 || (!newReplica && peer.ackFrame == peer.sentAckFrame))
        {
            return;
        }
        peer.sentAckFrame = peer.ackFrame;

        Writer message;
        message.Value(peer.ackFrame);
        message.Value(count);
        message.Bytes(body.Data().data(), body.Data().size());
        QueueMessage(peer, Ack, message.Data());
    }

    bool NetworkUtil::HandleAck(Session* session, ecs::World& world, Reader& reader)
    {
        uint32_t ackFrame = 0;
        uint32_t count = 0;
        if (!reader.Value(ackFrame) || !reader.Value(count) || count > reader.Remaining())
        {
            return false;
        }

        std::map<uint64_t, MemberValues> states;
        for (uint32_t i = 0; i < count; ++i)
        {
            uint32_t netId = 0;
            uint16_t index = 0;
            MemberName name;
            uint32_t size = 0;
            if (!reader.Value(netId) || !reader.Value(index) || !reader.String(name.first) || !reader.String(name.second) ||
                !reader.Value(size) || size > reader.Remaining())
            {
                return false;
            }
            std::vector<std::byte> data(size);
            reader.Bytes(data.data(), size);

            const auto replica = session->replicas.find(netId);
            if (replica == session->replicas.end() || !world.IsAlive(replica->second.entity))
            {
                continue;
            }

            const auto tree = GetTree(world, replica->second.entity);
            if (index < tree.size())
            {
                states[tree[index].id][name] = std::move(data);
            }
        }

        world.ProcessAllPending();
        world.RefreshTransformParents();
        SimulationUtil::Reconcile(world, ackFrame, states);

        std::erase_if(session->simulation.predictedSpawns, [&world, ackFrame](const PredictedSpawn& spawn)
        {
            if (spawn.frame > ackFrame)
            {
                return false;
            }
            const bool alive = world.IsAlive(spawn.entity);
            if (!spawn.confirmed && alive)
            {
                world.DestroyEntity(spawn.entity);
            }
            return !spawn.confirmed || !alive;
        });
        world.ProcessAllPending();
        return true;
    }

    void NetworkUtil::UpdateOwnership(Session* session, ecs::World& world)
    {
        DropStaleReplicas(session, world);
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
        const auto now = std::chrono::steady_clock::now();
        const auto latency = session->settings.latencyMilliseconds;
        const auto jitter = session->settings.jitterMilliseconds;
        for (const auto& peer : session->peers)
        {
            auto queued = std::exchange(peer->outgoing, {});
            if ((latency > 0 || jitter > 0) && !queued.empty())
            {
                auto due = now + std::chrono::milliseconds(latency + (jitter > 0 ? std::rand() % (jitter + 1) : 0));
                if (!peer->delayed.empty())
                {
                    due = std::max(due, peer->delayed.back().first);
                }
                peer->delayed.emplace_back(due, std::move(queued));
                queued = {};
            }

            peer->sending.insert(peer->sending.end(), queued.begin(), queued.end());
            while (!peer->delayed.empty() && peer->delayed.front().first <= now)
            {
                const auto& data = peer->delayed.front().second;
                peer->sending.insert(peer->sending.end(), data.begin(), data.end());
                peer->delayed.pop_front();
            }

            size_t offset = 0;
            while (!peer->failed && offset < peer->sending.size())
            {
                const auto sent = peer->socket.SendSome(peer->sending.data() + offset, peer->sending.size() - offset);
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
            peer->sending.erase(peer->sending.begin(), peer->sending.begin() + offset);
            if (peer->sending.size() > MaxBufferedBytes)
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
