#pragma once

#include "spark.h"
#include "engine/asset/AssetReference.h"
#include "engine/ecs/NewPrefab.h"
#include "engine/net/SimulationTypes.h"

namespace se::ecs
{
    class SystemUpdateData;
    class World;
}

namespace se::net::singleton_components
{
    struct NetworkSessionComponent;
}

namespace se::net::util
{
    // A predicted system may only read OwnerAuthority members (the inputs), members that never change,
    // and Predicted members, and may only write Predicted members of entities it has authority over.
    // OnSimulate may only read OwnerAuthority members (the inputs), members that never change, and
    // Predicted members, and may only write Predicted members of entities it has authority over.
    // It runs again for past frames, so anything else it does must check IsReplay.
    class SimulationUtil
    {
        using Session = singleton_components::NetworkSessionComponent;

    public:
        static bool CanPush(const Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity);
        static bool CanSimulate(const Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity);
        static uint32_t HashSystemName(std::string_view name);

        static std::optional<ecs::NewPrefab> SpawnPredicted(Session* session,
                                                            const ecs::SystemUpdateData& updateData,
                                                            const std::string& prefab,
                                                            const math::Vec3& pos);

        static std::optional<ecs::NewPrefab> SpawnPredicted(Session* session,
                                                    const ecs::SystemUpdateData& updateData,
                                                    const asset::AssetReference<ecs::Prefab>& prefab,
                                                    const math::Vec3& pos);

        static std::optional<ecs::NewPrefab> SpawnPredicted(Session* session,
                                            const ecs::SystemUpdateData& updateData,
                                            const std::shared_ptr<ecs::Prefab>& prefab,
                                            const math::Vec3& pos);

        // create must set IdFlags::Replicated, or a predicted copy is never matched with the server's.
        static std::optional<ecs::Id> SpawnPredicted(Session* session, const ecs::SystemUpdateData& updateData,
                                                     const std::function<ecs::Id()>& create);

        // Every peer must identify cause the same way, such as a bullet or a replicated entity, or the effect shows twice.
        static bool SpawnEffect(Session* session,
                                const ecs::Id& cause,
                                const std::string& path,
                                const math::Vec3& pos,
                                const math::Vec3& forward);

        static std::optional<bool> TestRewound(const Session* session,
                                               const ecs::Id& a,
                                               const geo::OBB& obbA,
                                               const ecs::Id& b,
                                               const geo::OBB& obbB);

        static void Simulate(ecs::World& world);
        static void Restore(ecs::World& world);
        static void BeginTick(ecs::World& world, float deltaTime);
        static void EndTick(ecs::World& world);
        static void Present(ecs::World& world, float alpha, float deltaTime);
        static void SkipTime(ecs::World& world, float seconds);
        static void Reconcile(ecs::World& world, uint32_t ackFrame, const std::map<uint64_t, MemberValues>& states);
        static void Reset(Session* session);

    private:
        static void Track(Session* session, const ecs::SystemUpdateData& updateData, const ecs::Id& entity);
        static void Interpolate(ecs::World& world, float deltaTime);
        static void RecordColliders(ecs::World& world);
    };
}
