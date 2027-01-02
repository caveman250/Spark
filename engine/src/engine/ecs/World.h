#pragma once

#include <array>

#include "engine/profiling/Profiler.h"
#include "Archetype.h"
#include "ComponentRecord.h"
#include "ecs_fwd.h"
#include "EntityRecord.h"
#include "NewPrefab.h"
#include "Observer.h"
#include "SceneRecord.h"
#include "SystemDeclaration.h"
#include "SystemRecord.h"
#include "SystemUpdateData.h"
#include "engine/ecs/components/ParentComponent.h"
#include "engine/math/Vec3.h"
#include "engine/memory/Arena.h"
#include "engine/reflect/TypeResolver.h"

#if SPARK_EDITOR
#include "editor/ui/PropertiesWindow.h"
#endif

namespace se::ecs::components
{
    struct ChildOf;
}

namespace se::ecs
{
    class Prefab;
    class EngineSystem;
    class AppSystem;
}

template<class C>
concept EngineSystemConcept = std::is_base_of_v<se::ecs::EngineSystem, C>;

template<class C>
concept AppSystemConcept = std::is_base_of_v<se::ecs::AppSystem, C>;

template<class Alloc>
struct std::hash<std::vector<se::ecs::Id, Alloc>>
{
    std::size_t operator()(const std::vector<se::ecs::Id, Alloc>& vec) const
    {
        std::size_t seed = vec.size();
        for (auto x: vec)
        {
            x = ((x >> 16) ^ x) * 0x45d9f3b;
            x = ((x >> 16) ^ x) * 0x45d9f3b;
            x = (x >> 16) ^ x;
            seed ^= x + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        }
        return seed;
    }
};

namespace se::ecs
{
    struct QueryArchetype
    {
        Archetype* archetype = nullptr;
        Id variantCompType = InvalidEntity;
    };

    class System;
    template<typename... Cs>
    class SignalActionBuilder;
    class BaseSignal;

    class World
    {
#if SPARK_EDITOR
        friend class editor::ui::PropertiesWindow;
#endif
        friend class System;
        template<typename... Cs>
        friend class Signal;
        template<typename... Cs>
        friend class SignalActionBuilder;

    public:
        World();

        void Init();
        void UpdateApp();
        void FixedUpdate();
        void FixedUpdateEngine();
        void LateUpdateApp();
        void UpdateEngine();
        void Render();
        void Shutdown();
        void TogglePause();
        bool Paused() const { return m_Paused; }

        Id LoadScene(std::string path);
        void UnloadScene(const Id& scene);
        void UnloadAllScenes();
        std::vector<Id> GetScenes() const;
        void DestroyScene(const Id& scene);
        void SaveScene(const Id& scene, const std::string& path, const math::Vec3& editorCameraPos, const math::Vec3& editorCameraDir, bool binary = false);
        const Id& GetDefaultScene() const { return m_DefaultScene; }
        void SetEntityScene(const Id& entity, const Id& scene);

        std::shared_ptr<asset::binary::Database>  CreatePrefabDatabaseFromEntity(Id entity);
        Prefab CreatePrefabFromEntity(Id entity);
        Prefab CreatePrefabFromDatabase(const std::shared_ptr<asset::binary::Database>& db);
        void SerialiseEntityChildren(const Id& entity,
                                        const std::map<Id, uint64_t>& entityMap,
                                        Prefab& prefab);

        NewPrefab InstantiatePrefab(const Id& scene,
            const Prefab& prefab,
            const math::Vec3* pos = nullptr,
            const math::Vec3* rot = nullptr,
            const math::Vec3* scale = nullptr,
            bool unlink = false);
        NewPrefab InstantiatePrefab(const Id& scene,
            const std::shared_ptr<Prefab>& prefab,
            const math::Vec3* pos = nullptr,
            const math::Vec3* rot = nullptr,
            const math::Vec3* scale = nullptr,
            bool unlink = false);
        void UnlinkPrefab(const Id& entity);
        const asset::AssetReference<Prefab>& GetPrefabForEntity(const Id& prefab);
        const PrefabRecord* FindPrefabRecord(const Id& entity) const;

#if SPARK_EDITOR
        void SaveSceneToTemp(const Id& id);
        Id ReloadSceneFromTemp(const Id& id);
        std::vector<std::pair<ecs::Id, reflect::Class*>> GetAllComponentTypes();
#endif
        void UnloadDefaultScene();

        Id CreateEntity(const std::string& name);
        Id CreateEntity(const Id& scene,
                        const std::string& name);
        // Creates count entities that each have the given components.
        template<typename... Cs>
        std::vector<Id> CreateEntities(const Id& scene,
                                       const std::string& name,
                                       size_t count);
        void RenameEntity(const Id& entity,
                        const std::string& name);
        void DestroyEntity(const Id& entity);
        // Remapping after undo relies on this order matching that of a prefab made from the entity.
        std::vector<Id> GetEntityTree(const Id& entity) const;
        Id DuplicateEntity(const Id& entity);
        void DuplicateChildren(const Id& entity, const Id& newEntity);
        std::vector<Id> GetEntities() const;
        std::vector<Id> GetComponentIds(const Id& entity) const;
        // Asset path and root entity of every prefab instance in every scene.
        std::vector<std::pair<std::string, Id>> GetPrefabInstances() const;
        // TransformComponent::parent points into component storage, which moves when entities are added, removed or changed.
        void RefreshTransformParents();
        std::vector<Id> GetRootEntities();
#if SPARK_EDITOR
        void SetUIVisibility(bool visible);
#endif

        template<typename T>
        bool HasComponent(const Id& entity);

        bool IsAlive(const Id& entity) const { return m_EntityRecords.contains(entity); }

        bool HasComponent(const Id& entity, const Id& component);
        void* GetComponent(const Id& entity, const Id& component);

        template<typename T>
        T* GetComponent(const Id& entity);

        template<typename T>
        T* AddComponent(const Id& entity);

        void* AddComponent(const Id& entity, const Id& comp, reflect::Type* type);

        void AddChild(const Id& entity,
                      const Id& childEntity);
        void InsertChild(const Id& entity,
                      const Id& childEntity,
                      size_t index);
        void RemoveChild(const Id& entity,
                         const Id& childEntity);
        const std::vector<Id>& GetSceneEntities(const Id& scene) const;
        const std::vector<SceneOutlineItem>& GetSceneOutline(const Id& scene) const;
        void SetSceneOutline(const Id& scene, std::vector<SceneOutlineItem> outline);
        const std::vector<Id>& GetChildren(const Id& entity) const;
        void GetChildrenRecursive(std::vector<Id>& vec, const Id& entity) const;
        Id GetParent(const Id& entity) const;

        template<typename T>
        void RemoveComponent(const Id& entity);

        void RemoveComponent(const Id& entity, const Id& comp);

        template<typename T>
        T* AddSingletonComponent();

        template<typename T>
        void RemoveSingletonComponent();

        template<typename T>
        T* GetSingletonComponent();

        System* GetAppSystem(const Id& systemId);
        System* GetEngineSystem(const Id& systemId);

        std::vector<reflect::ObjectBase*> GetSingletonComponents() const;

        template<typename T>
        void RegisterSystem();

        template<AppSystemConcept T>
        void CreateAppSystem();
        void DestroyAppSystem(const Id& id);

        template<EngineSystemConcept T>
        void CreateEngineSystem();
        void DestroyEngineSystem(const Id& id);

        template<typename T>
        void RegisterComponent();
        template<typename T>
        std::pair<Id, ComponentMutability> CreateComponentUsagePair(ComponentMutability type);

        bool IsChildOf(const Id& entity,
                       const Id& parent) const;

        template<typename T, typename Y>
        Id CreateObserver();
        void DestroyObserver(const Id& id);

        Id CreateScene(const std::string& name);

        const std::string* GetName(uint64_t id) const;
        int32_t* GetFlags(uint64_t id);
        const Id* GetScene(uint64_t id) const;
        // Ids are reused, so keep this with an Id that is held on to.
        uint32_t GetGeneration(uint64_t entity) const;
        void RunSimulationStep(const SystemPass& pass);
        std::vector<std::pair<std::string, Id>> GetReplicatedEntities() const;
        std::optional<std::pair<Id, reflect::Class*>> FindComponentType(std::string_view name) const;

        template<typename Func>
        void RunQuery(const std::vector<ComponentUsage>& components,
                  const VariantComponentUsage& variantComponent,
                  const std::vector<ComponentUsage>& singletonComponents,
                  Func&& func,
                  const SystemPass& pass = {});

        template<typename Func>
        bool ChildEach(const Id& entity,
               const System* system,
               const HeirachyQueryDeclaration& declaration,
               Func&& func);

        template<typename Func>
        void ParentQuery(const Id& entity,
                 const System* system,
                 const HeirachyQueryDeclaration& declaration,
                 Func&& func);

        void ProcessAllPending();
    private:
        struct SystemGroups
        {
            std::vector<std::vector<Id>> update = {};
            std::vector<std::vector<Id>> fixedUpdate = {};
            std::vector<std::vector<Id>> simulate = {};
            std::vector<std::vector<Id>> lateUpdate = {};
            std::vector<std::vector<Id>> render = {};
        };

        bool IsRunning() const { return m_Running; }

        void AddChildCommon(const Id& entity,
                      const Id& childEntity);


        void CollectArchetypes(const std::vector<ComponentUsage>& components,
                                const VariantComponentUsage& variantComponent,
                                std::vector<QueryArchetype>& archetypes);

        struct VariantQueryArchetype
        {
            Archetype* archetype = nullptr;
            ComponentUsage variantUsage = ComponentUsage(NullComponentType::GetComponentId(), ComponentMutability::Immutable);

            bool operator <(const VariantQueryArchetype& rhs) const
            {
                return archetype < rhs.archetype;
            }
        };

        template<typename Func>
        void HierarchyQuery(const Id& child,
                           const System* system,
                           const HeirachyQueryDeclaration& declaration,
                           Func&& func);

        template<typename Func>
        bool RecursiveChildEach(const Id& entity,
                                System* system,
                                const HeirachyQueryDeclaration& declaration,
                                Func&& func);

        template<typename Func>
        bool RecurseChildren(const Id& entity,
                             System* system,
                             const HeirachyQueryDeclaration& declaration,
                             Func&& func);

        static bool ValidateHierarchyQuery(const System* system,
                                          const HeirachyQueryDeclaration& declaration);

        void RunOnAllSystems(const std::function<void(const Id&)>& func,
                             const std::vector<std::vector<Id>>& systems,
                             bool parallel,
                             bool processPending);

        // Everything queued for one entity, applied together so that it only moves once.
        struct PendingComponentChanges
        {
            std::vector<std::pair<Id, void*>> added = { };
            std::vector<Id> removed = { };
        };

        PendingComponentChanges& GetPendingChanges(const Id& entity);
        void QueuePendingComponent(const Id& entity,
                                   const Id& comp,
                                   void* tempData);
        void* FindPendingComponent(const Id& entity,
                                   const Id& comp) const;
        void ApplyPendingChanges(const Id& entity,
                                 const PendingComponentChanges& changes);
        void MoveEntityToType(const Id& entity,
                              const Type& type);
        void NotifyComponentRemoved(const Id& entity,
                                    const Id& comp);

        static void CreateSystemInternal(std::unordered_map<Id, SystemRecord>& systemMap,
                                         const Id& system,
                                         const SystemDeclaration& pendingSystem);
        static void DestroySystemInternal(std::unordered_map<Id, SystemRecord>& systemMap,
                                          const Id& system);

        Id NewObserver();
        Id RecycleObserver();

        uint64_t NewEntity();
        uint64_t RecycleEntity();
        // Destroys the entities and their descendants together, so that each list is only compacted once.
        void DestroyEntitiesInternal(const std::vector<Id>& entities);
        void DestroyArchetype(Archetype* archetype);
        size_t MoveEntity(const Id& entity,
                          Archetype* archetype,
                          size_t entityIdx,
                          Archetype* nextArchetype);

        Archetype* GetArchetype(const Type& type,
                                bool createIfMissing);
        bool HasArchetype(const Type& type) const;
        void CreateArchetype(const Type& type);

        void ProcessPendingComponents();
        void ProcessPendingSystems();
        static void ProcessPendingSystems(std::vector<std::pair<Id, SystemDeclaration>>& pendingCreations,
                                          std::vector<Id>& pendingDeletions,
                                          std::unordered_map<Id, SystemRecord>& systemRecords,
                                          SystemGroups& systemGroups);
        void RunSystems(std::unordered_map<Id, SystemRecord>& systems,
                        const std::vector<std::vector<Id>>& groups,
                        const std::function<void(System&)>& func);
        void RunPendingSignals();
        static void RebuildSystemUpdateGroups(std::vector<std::vector<Id>>& updateGroups,
                                              std::unordered_map<Id, SystemRecord>& systems,
                                              std::function<bool(System*)>&& predicate);
        void ProcessPendingAppSystems();
        void ProcessPendingEngineSystems();
        void ProcessPendingEntityDeletions();

        void AddPendingSignal(std::function<void()>&& signal);

        bool m_Running = false;
        static thread_local int EachDepth;

        std::unordered_map<Id, Archetype> m_Archetypes = { };
        std::unordered_map<Type, Id> m_ArchetypeTypeLookup = { };
        std::unordered_map<Id, EntityRecord> m_EntityRecords = { };
        std::unordered_map<Id, SceneRecord> m_SceneRecords = { };
        std::unordered_map<Id, ComponentRecord> m_ComponentRecords = { };
        std::unordered_map<Id, reflect::ObjectBase*> m_SingletonComponents = { };
        std::unordered_map<Id, SystemRecord> m_AppSystems = { };
        std::unordered_map<Id, SystemRecord> m_EngineSystems = { };
        std::unordered_map<Id, std::unordered_map<Id, std::shared_ptr<BaseObserver>>> m_Observers;

        uint64_t m_EntityCounter = 1;
#if SPARK_EDITOR
        bool m_EntitiesChangedThisFrame = false;
#endif
        std::vector<uint64_t> m_FreeEntities = { };
        std::unordered_map<uint64_t, uint32_t> m_Generations;
        uint64_t m_ArchetypeCounter = 0;
        uint64_t m_ObserverCounter = 1;
        std::vector<Id> m_FreeObservers = { };
        Id m_DefaultScene = InvalidEntity;

        SystemGroups m_AppSystemGroups = { };
        SystemGroups m_EngineSystemGroups = { };
        std::mutex m_EntityMutex = { };
        std::mutex m_ComponentMutex = { };
        std::mutex m_SystemMutex = { };
        std::mutex m_ObserverMutex = { };
        std::mutex m_SignalMutex = { };

        std::vector<Id> m_PendingEntityDeletions = { };
        std::unordered_map<Id, PendingComponentChanges> m_PendingComponentChanges = { };
        std::vector<Id> m_PendingComponentEntities = { }; // keys of the above, in the order they were first changed

        std::vector<std::pair<Id, SystemDeclaration>> m_PendingAppSystemCreations = { };
        std::vector<Id> m_PendingAppSystemDeletions = { };
        std::vector<std::pair<Id, SystemDeclaration>> m_PendingEngineSystemCreations = { };
        std::vector<Id> m_PendingEngineSystemDeletions = { };
        // Holds components until they are moved into archetype storage. There are two so that one can be
        // cleared after each pass while observers queue more into the other.
        static constexpr size_t TempStoreBlockSize = 16'000'000;
        std::array<memory::Arena, 2> m_TempStores = { memory::Arena(TempStoreBlockSize),
                                                      memory::Arena(TempStoreBlockSize) };
        size_t m_CurrentTempStore = 0;
        memory::Arena& TempStore() { return m_TempStores[m_CurrentTempStore]; }
        bool m_Paused = false;

        std::vector<std::function<void()>> m_PendingSignals = { };

        struct IdMetaData
        {
            std::string name = {};
            int32_t flags = {};
            Id scene = {};
        };

        std::unordered_map<uint64_t, IdMetaData> m_IdMetaMap;
    };

    template<typename T>
    bool World::HasComponent(const Id& entity)
    {
        return HasComponent(entity, T::GetComponentId());
    }

    template<typename T, typename Y>
    Id World::CreateObserver()
    {
        static_assert(std::is_base_of_v<BaseObserver, T>, "Observers must inherit from BaseObserver");
        static_assert(std::is_base_of_v<Observer<Y>, T>, "Observers must inherit from Observer<Y>");

        auto guard = std::lock_guard(m_ObserverMutex);

        Id observer;
        if (!m_FreeObservers.empty())
        {
            observer = RecycleObserver();
        }
        else
        {
            observer = NewObserver();
        }

        m_Observers[Y::GetComponentId()][observer] = std::make_shared<T>();
        return observer;
    }

    template<typename T>
    T* World::GetComponent(const Id& entity)
    {
        if (!SPARK_VERIFY(!IsRunning()))
        {
            return nullptr;
        }

        return static_cast<T*>(GetComponent(entity, T::GetComponentId()));
    }

    template<typename T>
    void World::RegisterComponent()
    {
        if (T::s_ComponentId == static_cast<uint64_t>(0))
        {
            uint64_t id;
            if (!m_FreeEntities.empty())
            {
                id = RecycleEntity();
            }
            else
            {
                id = NewEntity();
            }

            const reflect::Type* type = reflect::TypeResolver<T>::Get();
            m_IdMetaMap[id].name = type->name;

            T::s_ComponentId = id;
        }

        if (!T::IsSingletonComponent() && !m_ComponentRecords.contains(T::GetComponentId()))
        {
            m_ComponentRecords.insert(std::make_pair(T::GetComponentId(),
                                                     ComponentRecord
                                                     {
                                                         .type = reflect::ClassResolver<T>::Get(),
                                                         .archetypeRecords = { },
                                                     }));
        }
    }

    template<typename T>
    std::pair<Id, ComponentMutability> World::CreateComponentUsagePair(ComponentMutability type)
    {
        return { T::GetComponentId(), type };
    }

    struct QueryResults
    {
        const std::vector<QueryArchetype>& archetypes;
        const std::vector<ComponentUsage>& componentUsage;
        const std::vector<ComponentUsage>& singletonComponents;
        const SystemUpdateData& updateData;
        const VariantComponentUsage& variantComponent;
    };

    template<typename Func>
    void World::RunQuery(const std::vector<ComponentUsage>& components,
                     const VariantComponentUsage& variantComponent,
                     const std::vector<ComponentUsage>& singletonComponents,
                     Func&& func,
                     const SystemPass& pass)
    {
        SPARK_PROFILE_BEGIN_BLOCK("World::Each");

        SPARK_ASSERT(EachDepth == 0, "Each may not be called recursively.");
        struct EachDepthGuard
        {
            explicit EachDepthGuard(int& depth) : depth(depth)
            {
                ++depth;
            }

            ~EachDepthGuard()
            {
                --depth;
            }

            int& depth;
        } depthGuard(EachDepth);

        SPARK_PROFILE_BEGIN_BLOCK("Collect Archetypes");
        std::vector<QueryArchetype> archetypes = { };
        CollectArchetypes(components, variantComponent, archetypes);
        SPARK_PROFILE_END_BLOCK

        SPARK_PROFILE_BEGIN_BLOCK("Collect Singletons");
        SystemUpdateData updateData = { };
        updateData.SetPass(pass);
        for (const auto& compUsage: singletonComponents)
        {
            updateData.AddSingletonComponent(compUsage.id, m_SingletonComponents.at(compUsage.id), compUsage.mutability);
        }
        SPARK_PROFILE_END_BLOCK

        QueryResults results = {
            .archetypes = archetypes,
            .componentUsage = components,
            .singletonComponents = singletonComponents,
            .updateData = updateData,
            .variantComponent = variantComponent
        };
        func(results);

    }

    template<typename Func>
    bool World::ChildEach(const Id& entity,
                          [[maybe_unused]] const System* system,
                          const HeirachyQueryDeclaration& declaration,
                          Func&& func)
    {
        SPARK_PROFILE_BEGIN_BLOCK("World::ChildEach");;

        if (!HasComponent<components::ParentComponent>(entity))
        {
            return false;
        }

#if !SPARK_DIST
        if (system)
        {
            if (!ValidateHierarchyQuery(system, declaration))
            {
                return false;
            }
        }
        else if (!SPARK_VERIFY(!m_Running, "ChildEach may not be called during world update without a system."))
        {
            return false;
        }
#endif
        bool hasNullVariant = false;
        if (declaration.variantComponentUsage.type_hash != 0)
        {
            for (const auto& type: declaration.variantComponentUsage.components)
            {
                if (type == InvalidEntity)
                {
                    hasNullVariant = true;
                    break;
                }
            }
        }

        SystemUpdateData updateData = { };
        for (const auto& compUsage: declaration.singletonComponentUsage)
        {
            updateData.AddSingletonComponent(compUsage.id, m_SingletonComponents.at(compUsage.id), compUsage.mutability);
        }

        for (const auto& child: GetChildren(entity))
        {
            updateData.ClearEntityData();
            std::vector entities = { child };
            updateData.SetEntities(entities);

            bool shouldSkip = false;
            for (const auto& comp: declaration.componentUsage)
            {
                if (!HasComponent(child, comp.id))
                {
                    shouldSkip = true;
                    break;
                }

                updateData.AddComponentArray(comp.id, GetComponent(child, comp.id), comp.mutability);
            }

            if (shouldSkip)
            {
                continue;
            }

            bool hasAnyVariant = false;
            for (const auto& comp: declaration.variantComponentUsage.components)
            {
                if (!HasComponent(child, comp) && comp != NullComponentType::GetComponentId())
                {
                    continue;
                }

                hasAnyVariant = true;
                updateData.AddVariantComponentArray(comp.id,
                                                    GetComponent(child, comp),
                                                    declaration.variantComponentUsage.mutability);
                break;
            }

            if (!hasAnyVariant)
            {
                if (hasNullVariant)
                {
                    hasAnyVariant = true;
                    updateData.AddVariantComponentArray(NullComponentType::GetComponentId(),
                                                    nullptr,
                                                    declaration.variantComponentUsage.mutability);
                }
                else if (!declaration.variantComponentUsage.components.empty())
                {
                    continue;
                }
            }

            if (func(updateData))
            {
                return true;
            }
        }

        return false;
    }

    template<typename Func>
    void World::HierarchyQuery(const Id& child,
                              [[maybe_unused]] const System* system,
                              const HeirachyQueryDeclaration& declaration,
                              Func&& func)
    {
#if !SPARK_DIST
        if (system)
        {
            if (!ValidateHierarchyQuery(system, declaration))
            {
                return;
            }
        }
        else if (!SPARK_VERIFY(!m_Running, "ChildEach may not be called during world update without a system."))
        {
            return;
        }
#endif

        SystemUpdateData updateData = { };
        for (const auto& compUsage: declaration.singletonComponentUsage)
        {
            updateData.AddSingletonComponent(compUsage.id, m_SingletonComponents.at(compUsage.id), compUsage.mutability);
        }
        updateData.SetEntities({ child });
        for (const auto& comp: declaration.componentUsage)
        {
            updateData.AddComponentArray(comp.id,
                                         GetComponent(child, comp.id),
                                         comp.mutability);
        }

        bool didFindVariant = declaration.variantComponentUsage.components.empty();
        if (!didFindVariant)
        {
            for (const auto& comp: declaration.variantComponentUsage.components)
            {
                if (HasComponent(child, comp))
                {
                    updateData.AddComponentArray(comp,
                                                 GetComponent(comp, child),
                                                 declaration.variantComponentUsage.mutability);
                    didFindVariant = true;
                    break;
                }
            }
        }
        if (!didFindVariant)
        {
            updateData.AddComponentArray(InvalidEntity,
                                         nullptr,
                                         ComponentMutability::Immutable);
        }

        func(updateData);
    }

    template<typename Func>
    void World::ParentQuery(const Id& entity,
                            const System* system,
                            const HeirachyQueryDeclaration& declaration,
                            Func&& func)
    {
        Id parent = GetParent(entity);
        if (parent == InvalidEntity)
        {
            return;
        }

        HierarchyQuery(parent, system, declaration, func);
    }

    template<typename Func>
    bool World::RecursiveChildEach(const Id& entity,
                                   System* system,
                                   const HeirachyQueryDeclaration& declaration,
                                   Func&& func)
    {
        SPARK_PROFILE_BEGIN_BLOCK("World::RecursiveChildEach");

        if (RecurseChildren(entity, system, declaration, func))
        {
            return true;
        }

        return false;
    }

    template<typename Func>
    bool World::RecurseChildren(const Id& entity,
                                System* system,
                                const HeirachyQueryDeclaration& declaration,
                                Func&& func)
    {
        if (HasComponent<components::ParentComponent>(entity))
        {
            for (const auto& child: m_EntityRecords.at(entity).children)
            {
                if (RecurseChildren(child, system, declaration, func))
                {
                    return true;
                }
            }

            if (ChildEach(entity, system, declaration, func))
            {
                return true;
            }
        }

        return false;
    }

    template<typename T>
    T* World::AddComponent(const Id& entity)
    {
        auto guard = std::lock_guard(m_ComponentMutex);

        if (!SPARK_VERIFY(!HasComponent<T>(entity)))
        {
            return nullptr;
        }

        T* tempComp = TempStore().Alloc<T>();
        GetPendingChanges(entity).added.emplace_back(T::GetComponentId(), tempComp);
        return tempComp;
    }

    template<typename... Cs>
    std::vector<Id> World::CreateEntities(const Id& scene,
                                          const std::string& name,
                                          const size_t count)
    {
        std::vector<Id> entities;
        entities.reserve(count);
        for (size_t i = 0; i < count; ++i)
        {
            const auto entity = CreateEntity(scene, name);
            if (entity == InvalidEntity)
            {
                break;
            }
            (AddComponent<Cs>(entity), ...);
            entities.push_back(entity);
        }
        return entities;
    }

    template<typename T>
    void World::RemoveComponent(const Id& entity)
    {
        RemoveComponent(entity, T::GetComponentId());
    }


    template<EngineSystemConcept T>
    void World::CreateEngineSystem()
    {
        SystemDeclaration systemReg = T::GetSystemDeclaration();
        auto guard = std::lock_guard(m_SystemMutex);
        m_PendingEngineSystemCreations.push_back({ T::GetSystemId(), systemReg });
        if (SPARK_VERIFY(!m_EngineSystems.contains(T::GetSystemId())))
        {
            m_EngineSystems.insert(std::make_pair(T::GetSystemId(), SystemRecord { reflect::ClassResolver<T>::Get(), nullptr }));
        }
    }

    template<typename T>
    void World::RegisterSystem()
    {
        if (T::s_SystemId == static_cast<uint64_t>(0))
        {
            uint64_t id;
            if (!m_FreeEntities.empty())
            {
                id = RecycleEntity();
            }
            else
            {
                id = NewEntity();
            }
            const reflect::Type* type = reflect::TypeResolver<T>::Get();
            m_IdMetaMap[id].name = type->name;

            T::s_SystemId = id;
        }
    }

    template<AppSystemConcept T>
    void World::CreateAppSystem()
    {
        SystemDeclaration systemReg = T::GetSystemDeclaration();
        auto guard = std::lock_guard(m_SystemMutex);
        m_PendingAppSystemCreations.push_back({ T::GetSystemId(), systemReg });
        if (SPARK_VERIFY(!m_AppSystems.contains(T::GetSystemId())))
        {
            m_AppSystems.insert(std::make_pair(T::GetSystemId(), SystemRecord { reflect::ClassResolver<T>::Get(), nullptr }));
        }
    }

    template<typename T>
    T* World::AddSingletonComponent()
    {
        auto guard = std::lock_guard(m_ComponentMutex);

        if (!SPARK_VERIFY(!m_SingletonComponents.contains(T::GetComponentId())))
        {
            return nullptr;
        }

        m_SingletonComponents.insert(std::make_pair(T::GetComponentId(), new T()));
        return static_cast<T*>(m_SingletonComponents.at(T::GetComponentId()));
    }

    template<typename T>
    void World::RemoveSingletonComponent()
    {
        auto guard = std::lock_guard(m_ComponentMutex);

        if (!SPARK_VERIFY(m_SingletonComponents.contains(T::GetComponentId())))
        {
            return;
        }

        delete m_SingletonComponents.at(T::GetComponentId());
        m_SingletonComponents.erase(T::GetComponentId());
    }

    template<typename T>
    T* World::GetSingletonComponent()
    {
        if (!SPARK_VERIFY(!IsRunning()))
        {
            return nullptr;
        }

        if (!SPARK_VERIFY(m_SingletonComponents.contains(T::GetComponentId())))
        {
            return nullptr;
        }

        return static_cast<T*>(m_SingletonComponents.at(T::GetComponentId()));
    }
}
