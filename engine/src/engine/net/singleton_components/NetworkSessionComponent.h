#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/net/NetworkTypes.h"

namespace se::net::singleton_components
{
    // Changed through net::util::NetworkUtil, apart from the callbacks.
    struct NetworkSessionComponent : ecs::Component
    {
        SPARK_SINGLETON_COMPONENT()

        // Server only.
        std::function<void(PeerId)> onPeerConnected;
        std::function<void(PeerId)> onPeerDisconnected;

        NetworkRole role = NetworkRole::Offline;
        ConnectionSettings settings;
        PeerId localPeer = ServerPeer;
        PeerId nextPeer = 1;
        uint32_t nextNetId = 1;
        Socket listener;
        std::vector<std::unique_ptr<Peer>> peers;
        std::vector<PeerId> newPeers;
        std::chrono::steady_clock::time_point connectDeadline;
        std::chrono::steady_clock::time_point nextConnectAttempt;
        std::map<uint32_t, Replica> replicas;
        std::unordered_map<uint64_t, PeerId> owners;
        // Set while the client has replicas to destroy after disconnecting.
        std::vector<ecs::Id> orphans;
        // Effects the server has yet to send. Systems add to these from worker threads.
        std::vector<ParticleEffect> pendingEffects;
        std::mutex pendingEffectsMutex;
    };
}
