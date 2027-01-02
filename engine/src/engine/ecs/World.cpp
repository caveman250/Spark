#include "World.h"
#include "engine/net/util/SimulationUtil.h"

#include "Prefab.h"
#include "SceneSaveData.h"
#include "SystemUtil.h"
#include "Widgets.generated.h"
#include "components/ParentComponent.h"
#include "components/RootComponent.h"
#include "engine/profiling/Profiler.h"
#include "engine/containers/MapUtil.h"
#include "engine/ecs/Signal.h"
#include "engine/ecs/System.h"
#include "engine/io/VFS.h"
#include "engine/reflect/Reflect.h"
#include "engine/reflect/Util.h"
#include "engine/render/Renderer.h"
#include "engine/render/render_fwd.h"
#include "engine/render/opengl/DeferredOpenGLOperations.h"
#include "engine/render/singleton_components/MeshRenderComponent.h"
#include "engine/string/util/StringUtil.h"
#include "engine/threads/ThreadPool.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "ecs_fwd.h"
#include "components/TransformComponent.h"
#include "engine/ecs/Prefab.h"

#include <new>
#include <unordered_set>

namespace se::ecs
{
    thread_local int World::EachDepth = 0;

    std::vector<Id> World::GetEntityTree(const Id& entity) const
    {
        std::vector<Id> tree = { entity };
        if (const auto it = m_EntityRecords.find(entity); it != m_EntityRecords.end())
        {
            for (const auto& child : it->second.children)
            {
                const auto descendants = GetEntityTree(child);
                tree.insert(tree.end(), descendants.begin(), descendants.end());
            }
        }
        return tree;
    }

    Id World::CreateEntity(const std::string& name)
    {
        return CreateEntity(m_DefaultScene, name);
    }

    Id World::CreateEntity(const Id& scene,
        const std::string& name)
    {
        auto guard = std::lock_guard(m_EntityMutex);
        uint64_t entityId;
        if (!m_FreeEntities.empty())
        {
            entityId = RecycleEntity();
        }
        else
        {
            entityId = NewEntity();
        }

        if (entityId == InvalidEntity)
        {
            SPARK_ASSERT(false, "Max number of entities reached.");
            return InvalidEntity;
        }

        int32_t flags = 0; // TODO remove?
        m_IdMetaMap[entityId] = { name, flags, scene };
        auto emptyArchetype = GetArchetype({}, true);
        SPARK_ASSERT(!m_EntityRecords.contains(entityId));
        [[maybe_unused]] auto result = m_EntityRecords.insert(std::make_pair(entityId, EntityRecord
                                              {
                                                  .archetype = emptyArchetype,
                                                  .entity_idx = 0 // not valid for null archetype
                                              }));
        m_SceneRecords.at(scene).entities.push_back(entityId);

        SPARK_ASSERT(result.second);

        AddComponent<components::RootComponent>(entityId);
        [[maybe_unused]] auto& record = m_EntityRecords.at(entityId);
        SPARK_ASSERT(record.archetype);

#if SPARK_EDITOR
        auto editorRuntime = Application::Get()->GetEditor();
        if (scene != editorRuntime->GetEditorScene().id && scene != m_DefaultScene)
        {
            m_EntitiesChangedThisFrame = true;
        }
#endif
    
        return entityId;
    }

    void World::RenameEntity(const Id& entity,
        const std::string& name)
    {
        auto guard = std::lock_guard(m_EntityMutex);
        const auto it = m_IdMetaMap.find(entity);
        if (SPARK_VERIFY(it != m_IdMetaMap.end()))
        {
            it->second.name = name;
        }
    }

    void World::DestroyEngineSystem(const Id& id)
    {
        auto guard = std::lock_guard(m_SystemMutex);
        m_PendingEngineSystemDeletions.push_back(id);
    }

    System* World::GetAppSystem(const Id& systemId)
    {
        const auto it = m_AppSystems.find(systemId);
        if (it != m_AppSystems.end())
        {
            return it->second.instance;
        }

        return nullptr;
    }

    System* World::GetEngineSystem(const Id& systemId)
    {
        const auto it = m_EngineSystems.find(systemId);
        if (it != m_EngineSystems.end())
        {
            return it->second.instance;
        }

        return nullptr;
    }

    std::vector<reflect::ObjectBase*> World::GetSingletonComponents() const
    {
        return ::se::util::ToValueArray<reflect::ObjectBase*>(m_SingletonComponents);
    }

    void World::DestroyAppSystem(const Id& id)
    {
        auto guard = std::lock_guard(m_SystemMutex);
        m_PendingAppSystemDeletions.push_back(id);
    }

    uint32_t World::GetGeneration(const uint64_t entity) const
    {
        const auto it = m_Generations.find(entity);
        return it != m_Generations.end() ? it->second : 0;
    }

    uint64_t World::NewEntity()
    {
        return m_EntityCounter++;
    };

    uint64_t World::RecycleEntity()
    {
        const auto entity = m_FreeEntities.back();
        m_FreeEntities.pop_back();

        return entity;
    }

    void* World::GetComponent(const Id& entity, const Id& component)
    {
        const EntityRecord& record = m_EntityRecords.at(entity);
        auto& compInfo = m_ComponentRecords.at(component);
        const Archetype* archetype = record.archetype;
        const auto it = compInfo.archetypeRecords.find(archetype->id);
        const bool hasComp = it != compInfo.archetypeRecords.end();

        if (!hasComp)
        {
            return FindPendingComponent(entity, component);
        }

        const ArchetypeComponentKey& archetypeRecord = it->second;
        const auto& compList = archetype->components.at(archetypeRecord);
        void* comp = compList.GetComponent(record.entity_idx);
        return comp;
    }

    void World::DestroyEntitiesInternal(const std::vector<Id>& entities)
    {
#if SPARK_EDITOR
        const auto editorRuntime = Application::Get()->GetEditor();
#endif

        SPARK_PROFILE_BEGIN_BLOCK("DestroyEntities::Collect");
        // Children come before their parents.
        std::vector<Id> ordered;
        std::unordered_set<Id> doomed;
        const std::function<void(const Id&)> collect = [&](const Id& entity)
        {
            if (entity == InvalidEntity || doomed.contains(entity))
            {
                return;
            }

            const auto it = m_EntityRecords.find(entity);
            if (!SPARK_VERIFY(it != m_EntityRecords.end()))
            {
                return;
            }

            doomed.insert(entity);
            for (const auto& child: it->second.children)
            {
                collect(child);
            }
            ordered.push_back(entity);
        };
        for (const auto& entity: entities)
        {
            collect(entity);
        }

        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("DestroyEntities::NotifyRemoved");
        // Observers see every entity while it is still intact.
        for (const auto& entity: ordered)
        {
#if SPARK_EDITOR
            if (entity == editorRuntime->GetSelectedEntity())
            {
                editorRuntime->SelectEntity(InvalidEntity);
            }
            const auto& scene = m_IdMetaMap[entity].scene;
            if (scene != editorRuntime->GetEditorScene() && scene != m_DefaultScene)
            {
                m_EntitiesChangedThisFrame = true;
            }
#endif
            const auto typeVector = m_EntityRecords.at(entity).archetype->typeVector;
            for (const auto& comp: typeVector)
            {
                NotifyComponentRemoved(entity, comp);
            }
        }

        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("DestroyEntities::Unlink");
        std::unordered_set<Archetype*> archetypes;
        std::unordered_set<Id> parents;
        std::unordered_set<Id> scenes;
        for (const auto& entity: ordered)
        {
            const auto& record = m_EntityRecords.at(entity);
            archetypes.insert(record.archetype);
            if (record.parent != InvalidEntity && !doomed.contains(record.parent))
            {
                parents.insert(record.parent);
            }
            scenes.insert(*entity.scene);
        }

        const auto isDoomed = [&doomed](const Id& entity) { return doomed.contains(entity); };
        for (const auto& parent: parents)
        {
            std::erase_if(m_EntityRecords.at(parent).children, isDoomed);
        }

        for (const auto& scene: scenes)
        {
            auto& sceneRecord = m_SceneRecords.at(scene);
            std::erase_if(sceneRecord.entities, isDoomed);
            std::erase_if(sceneRecord.prefabs,
                          [&isDoomed](const PrefabRecord& record) { return isDoomed(record.entity); });
        }

        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("DestroyEntities::CompactArchetypes");
        for (Archetype* archetype: archetypes)
        {
            // Only archetypes with components keep their entities in row order.
            if (!archetype->components.empty())
            {
                std::vector<bool> remove(archetype->entities.size());
                size_t nextIdx = 0;
                for (size_t i = 0; i < archetype->entities.size(); ++i)
                {
                    remove[i] = isDoomed(archetype->entities[i]);
                    if (!remove[i])
                    {
                        m_EntityRecords.at(archetype->entities[i]).entity_idx = nextIdx++;
                    }
                }

                for (auto& componentList: archetype->components)
                {
                    componentList.RemoveComponents(remove);
                }
            }

            std::erase_if(archetype->entities, isDoomed);
            if (archetype->entities.empty() && !archetype->typeVector.empty())
            {
                DestroyArchetype(archetype);
            }
        }

        for (const auto& entity: ordered)
        {
            m_PendingComponentChanges.erase(entity);
            m_EntityRecords.erase(entity);
            m_FreeEntities.push_back(entity);
            ++m_Generations[entity];
        }
    }

    void World::DestroyArchetype(Archetype* archetype)
    {
        for (const auto& comp: archetype->typeVector)
        {
            m_ComponentRecords[comp].archetypeRecords.erase(archetype->id);
        }

        m_ArchetypeTypeLookup.erase(archetype->type);
        m_Archetypes.erase(archetype->id);
    }

    bool World::HasComponent(const Id& entity, const Id& component)
    {
        const EntityRecord& record = m_EntityRecords.at(entity);
        const Archetype* archetype = record.archetype;
        if (!archetype)
        {
            return false;
        }

        const auto& compInfo = m_ComponentRecords[component];
        if (compInfo.archetypeRecords.contains(archetype->id))
        {
            return true;
        }

        // need to check pending comps.
        return FindPendingComponent(entity, component) != nullptr;
    }

    void* World::FindPendingComponent(const Id& entity, const Id& component) const
    {
        if (const auto changes = m_PendingComponentChanges.find(entity); changes != m_PendingComponentChanges.end())
        {
            for (const auto& [comp, tempData]: changes->second.added)
            {
                if (comp == component)
                {
                    return tempData;
                }
            }
        }

        return nullptr;
    }

    void World::QueuePendingComponent(const Id& entity, const Id& comp, void* tempData)
    {
        // Applying the same component twice would corrupt the archetype's storage.
        if (!SPARK_VERIFY(!HasComponent(entity, comp)))
        {
            return;
        }

        GetPendingChanges(entity).added.emplace_back(comp, tempData);
    }

    World::PendingComponentChanges& World::GetPendingChanges(const Id& entity)
    {
        const auto [it, inserted] = m_PendingComponentChanges.try_emplace(entity);
        if (inserted)
        {
            m_PendingComponentEntities.push_back(entity);
        }

        return it->second;
    }

    bool World::HasArchetype(const Type& type) const
    {
        return m_ArchetypeTypeLookup.contains(type);
    }

    void World::CreateArchetype(const Type& type)
    {
        SPARK_PROFILE_BEGIN_BLOCK("World::CreateArchetype");
        TypeVector typeVector = {};
        for (size_t i = 0; i < NumComponents; ++i)
        {
            if (type.test(i))
            {
                typeVector.push_back(i + 1);
            }
        }

        Archetype archetype = {
            .id = m_ArchetypeCounter++,
            .type = type,
            .typeVector = typeVector,
            .entities = {},
            .components = {}
        };

        archetype.components.reserve(typeVector.size());
        for (const auto& compType : typeVector)
        {
            SPARK_ASSERT(compType.name != nullptr);
            auto& compInfo = m_ComponentRecords[compType];
            archetype.components.emplace_back(compInfo.type);
        }

        const Id archetypeId = archetype.id;
        m_Archetypes.emplace(archetypeId, std::move(archetype));
        m_ArchetypeTypeLookup.insert(std::make_pair(type, archetypeId));

        for (size_t i = 0; i < typeVector.size(); ++i)
        {
            auto& compInfo = m_ComponentRecords[typeVector[i]];
            compInfo.archetypeRecords.insert(std::make_pair(archetypeId, i));
        }
    }

    size_t World::MoveEntity(const Id& entity, Archetype* archetype, size_t entityIdx, Archetype* nextArchetype)
    {
        //need to update all entity records when an archetype is updated ew.
        const size_t nextEntityIdx = nextArchetype->entities.size();
        SPARK_PROFILE_BEGIN_BLOCK(profiling::Profiler::Get().IsRecording()
            ? std::format("World::MoveEntity source={} destination={} components={}",
                          archetype->entities.size(), nextEntityIdx, nextArchetype->components.size())
            : std::string{});
        SPARK_PROFILE_BEGIN_BLOCK("MoveEntity::EnsureCapacity");
        for (auto& componentList : nextArchetype->components)
        {
            if (!componentList.EnsureCapacity(componentList.Count() + 1))
            {
                throw std::bad_alloc();
            }
        }

        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("MoveEntity::CopyComponents");
        std::vector<std::pair<Id, uint8_t*>> compData;
        for (size_t i = 0; i < archetype->components.size(); ++i)
        {
            Id id = archetype->typeVector[i];
            uint8_t* data = archetype->components[i].GetComponent(entityIdx);

            compData.emplace_back(std::make_pair(id, data));
        }

        // copy to new archetype
        std::set<Id> componentsAccountedFor = {};
        for (auto& data: compData)
        {
            auto compInfo = m_ComponentRecords[data.first];
            if (!compInfo.archetypeRecords.contains(nextArchetype->id))
            {
                // not part of new archetype
                continue;
            }
            ArchetypeComponentKey& aRecord = compInfo.archetypeRecords[nextArchetype->id];
            nextArchetype->components[aRecord].AddComponent(data.second);

            componentsAccountedFor.insert(data.first);
        }

        // add missing components
        for (size_t i = 0; i < nextArchetype->components.size(); ++i)
        {
            if (!componentsAccountedFor.contains(nextArchetype->typeVector[i]))
            {
                nextArchetype->components[i].ReserveComponent();
            }
        }

        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("MoveEntity::RemoveFromSource");
        // remove from og archetype
        for (size_t i = 0; i < archetype->components.size(); ++i)
        {
            archetype->components[i].RemoveComponent(entityIdx);
        }

        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("MoveEntity::UpdateRecords");
        if (archetype->components.empty())
        {
            std::erase(archetype->entities, entity);
        }
        else
        {
            const Id lastEntity = archetype->entities.back();
            archetype->entities[entityIdx] = lastEntity;
            m_EntityRecords.at(lastEntity).entity_idx = entityIdx;
            archetype->entities.pop_back();
        }
        nextArchetype->entities.push_back(entity);
        SPARK_PROFILE_END_BLOCK

        if (archetype->entities.empty() && !archetype->typeVector.empty())
        {
            DestroyArchetype(archetype);
        }

        if (nextArchetype->components.size() > 0)
        {
            return nextEntityIdx;
        }

        return 0;
    }

    World::World()
    {
        CreateArchetype({});
    }

    void World::ProcessAllPending()
    {
        SPARK_ASSERT(!m_Running);

         if (!m_PendingComponentEntities.empty() ||
             !m_PendingAppSystemCreations.empty() || !m_PendingAppSystemDeletions.empty() ||
             !m_PendingEngineSystemCreations.empty() || !m_PendingEngineSystemDeletions.empty() ||
             !m_PendingEntityDeletions.empty())
         {
            ProcessPendingComponents();
            ProcessPendingSystems();
            ProcessPendingEntityDeletions();
         }
    }

    Archetype* World::GetArchetype(const Type& type, const bool createIfMissing)
    {
        if (!HasArchetype(type))
        {
            if (!createIfMissing)
            {
                return nullptr;
            }

            CreateArchetype(type);
        }

        const auto lookup = m_ArchetypeTypeLookup.at(type);
        const auto ret = &m_Archetypes.at(lookup);
        SPARK_ASSERT(ret);
        return ret;
    }

    void World::Init()
    {
        m_Running = true;

        ProcessPendingComponents();
        ProcessPendingSystems();
        ProcessPendingComponents(); // system init may have modified components

        m_Running = false;
    }

    void World::RunSystems(std::unordered_map<Id, SystemRecord>& systems,
                           const std::vector<std::vector<Id>>& groups,
                           const std::function<void(System&)>& func)
    {
        RunOnAllSystems([&systems, &func](const Id& systemId)
        {
            SPARK_PROFILE_BEGIN_BLOCK(systemId.name->c_str());
            if (auto* system = systems.at(systemId).instance)
            {
                func(*system);
            }
        }, groups, true, true);

#if OPENGL_RENDERER
        render::opengl::DeferredOpenGLOperations::Get()->ExecuteDeferredOps();
#endif
    }

    void World::RunPendingSignals()
    {
        const auto pendingSignals = std::move(m_PendingSignals);
        m_PendingSignals.clear();
        for (const auto& signal : pendingSignals)
        {
            SPARK_PROFILE_BEGIN_BLOCK("Execute Signals");
            signal();
        }
        ProcessAllPending();
    }

    void World::UpdateApp()
    {
        SPARK_PROFILE_FUNCTION();
        ProcessAllPending();
        RunSystems(m_AppSystems, m_AppSystemGroups.update, [](System& system) { system.Update(); });
    }

    void World::FixedUpdate()
    {
        SPARK_PROFILE_FUNCTION();
        ProcessAllPending();
        RunSystems(m_AppSystems, m_AppSystemGroups.fixedUpdate, [](System& system) { system.FixedUpdate(); });
        net::util::SimulationUtil::Simulate(*this);
        FixedUpdateEngine();
        RunPendingSignals();
    }

    void World::FixedUpdateEngine()
    {
        SPARK_PROFILE_FUNCTION();
        ProcessAllPending();
        RunSystems(m_EngineSystems, m_EngineSystemGroups.fixedUpdate, [](System& system) { system.FixedUpdate(); });
    }

    void World::LateUpdateApp()
    {
        SPARK_PROFILE_FUNCTION();
        ProcessAllPending();
        RunSystems(m_AppSystems, m_AppSystemGroups.lateUpdate, [](System& system) { system.LateUpdate(); });
    }

    void World::UpdateEngine()
    {
        SPARK_PROFILE_FUNCTION();
        ProcessAllPending();
        SPARK_PROFILE_BEGIN_BLOCK("Update");
        RunSystems(m_EngineSystems, m_EngineSystemGroups.update, [](System& system) { system.Update(); });
        SPARK_PROFILE_END_BLOCK;
        SPARK_PROFILE_BEGIN_BLOCK("LateUpdate");
        RunSystems(m_EngineSystems, m_EngineSystemGroups.lateUpdate, [](System& system) { system.LateUpdate(); });
        SPARK_PROFILE_END_BLOCK;
        RunPendingSignals();

#if SPARK_EDITOR
        if (m_EntitiesChangedThisFrame)
        {
            SPARK_PROFILE_BEGIN_BLOCK("World::OnEntitiesChanged");
            Application::Get()->GetEditor()->OnEntitiesChanged();
            ProcessAllPending();
            m_EntitiesChangedThisFrame = false;
        }
#endif

        //DumpWidgetHierarchy();
    }

    void World::Render()
    {
        GetSingletonComponent<render::singleton_components::MeshRenderComponent>()->layerRenderGroups.clear();

        m_Running = true;

        const auto renderer = render::Renderer::Get<render::Renderer>();
        const bool parallel = renderer->SupportsMultiThreadedRendering();

        RunOnAllSystems([this](auto&& systemId)
        {
            SPARK_PROFILE_BEGIN_BLOCK(systemId.name->c_str());
            if (auto* system = m_EngineSystems[systemId].instance)
            {
                system->Render();
            }
        }, m_EngineSystemGroups.render, parallel, false);

        RunOnAllSystems([this](auto&& systemId)
        {
            SPARK_PROFILE_BEGIN_BLOCK(systemId.name->c_str());
            if (auto* system = m_AppSystems[systemId].instance)
            {
                system->Render();
            }
        }, m_AppSystemGroups.render, parallel, false);

        m_Running = false;
    }

    void World::Shutdown()
    {
        m_Running = true;

        RunOnAllSystems([this](auto&& systemId)
        {
            if (auto* system = m_EngineSystems[systemId].instance)
            {
                system->Shutdown();
            }
        }, m_EngineSystemGroups.update, true, true);

        RunOnAllSystems([this](auto&& systemId)
        {
            if (auto* system = m_AppSystems[systemId].instance)
            {
                system->Shutdown();
            }
        }, m_AppSystemGroups.update, true, true);

        RunOnAllSystems([this](auto&& systemId)
        {
            if (auto* system = m_EngineSystems[systemId].instance)
            {
                system->Shutdown();
            }
        }, m_EngineSystemGroups.render, true, true);

        RunOnAllSystems([this](auto&& systemId)
        {
            if (auto* system = m_AppSystems[systemId].instance)
            {
                system->Shutdown();
            }
        }, m_AppSystemGroups.render, true, true);

        m_Running = false;

        ProcessAllPending();
    }

    void World::TogglePause()
    {
        m_Paused = !m_Paused;
    }

    Id World::LoadScene(std::string path)
    {
        auto db = asset::binary::Database::Load(path, true);
        auto type = reflect::TypeResolver<SceneSaveData>::Get();
        SceneSaveData obj = {};
        auto root = db->GetRoot();
        type->Deserialize(&obj, root, {});

        // TODO Save scene name
        auto scene = CreateScene("Scene");

        std::unordered_map<uint64_t, Id> idRemap = {};
        for (const auto& entity : obj.m_Entities)
        {
            auto newId = CreateEntity(scene, entity.name);
            idRemap[entity.entity] = newId;
            auto& meta = m_IdMetaMap[newId];
            meta.flags = entity.flags;

            for (auto* component : entity.components)
            {
                if (component->GetStaticComponentId() != components::RootComponent::GetComponentId()) // Already added by CreateEntity.
                {
                    auto* reflect = component->GetReflectType();
                    void* tempData = TempStore().AllocUninitialized<Component>(reflect->size);
                    reflect->inplace_copy_constructor(tempData, component);
                    QueuePendingComponent(newId, component->GetStaticComponentId(), tempData);
                }

                delete component;
            }
        }
        std::vector<Id> prefabIds = {};
        for (const auto& prefab : obj.m_Prefabs)
        {
            Id entity = InstantiatePrefab(scene, prefab.prefab.GetAsset()).GetEntity();
            prefabIds.push_back(entity);
            if (auto* transform = GetComponent<components::TransformComponent>(entity))
            {
                transform->pos = prefab.pos;
                transform->rot = prefab.rot;
                transform->scale = prefab.scale;
            }
            if (auto* rect = GetComponent<ui::components::RectTransformComponent>(entity); rect && prefab.hasRect)
            {
                rect->anchors = prefab.anchors;
                rect->minX = prefab.minX;
                rect->minY = prefab.minY;
                rect->maxX = prefab.maxX;
                rect->maxY = prefab.maxY;
            }
        }

        for (const auto& entity : obj.m_Entities)
        {
            const auto& remappedEntity = idRemap[entity.entity];
            for (auto child : entity.children)
            {
                AddChild(remappedEntity, idRemap[child]);
            }
        }

        constexpr const char* editor_scene = "editor_scene_";
        auto it = path.find(editor_scene);
        if (it != std::string::npos)
        {
            path.replace(it, string::util::ConstLength(editor_scene), "");
        }
        m_SceneRecords[scene].path = path;

        for (auto& item : obj.m_Outline)
        {
            if (item.isFolder)
            {
                continue;
            }

            if (item.isPrefab)
            {
                item.entity = item.entity < prefabIds.size() ? prefabIds[item.entity].id : InvalidEntity;
                item.isPrefab = false;
            }
            else
            {
                const auto remapped = idRemap.find(item.entity);
                item.entity = remapped != idRemap.end() ? remapped->second.id : InvalidEntity;
            }
        }
        m_SceneRecords[scene].outline = std::move(obj.m_Outline);

#if SPARK_EDITOR
        m_EntitiesChangedThisFrame = true;
#endif

        return scene;
    }

    void World::UnloadScene(const Id& scene)
    {
        const auto it = m_SceneRecords.find(scene);
        if (!SPARK_VERIFY(it != m_SceneRecords.end()))
        {
            return;
        }

        for (const Id& entity : it->second.entities)
        {
            if (HasComponent<components::RootComponent>(entity))
            {
                DestroyEntity(entity);
            }
        }
    }

    void World::UnloadAllScenes()
    {
#if SPARK_EDITOR
        auto* editor = Application::Get()->GetEditor();
#endif
        for (const auto& [id, _] : m_SceneRecords)
        {
#if SPARK_EDITOR
            if (id == editor->GetEditorScene())
            {
                continue;
            }
#endif
            UnloadScene(id);
        }
    }

    std::vector<Id> World::GetScenes() const
    {
        std::vector<Id> scenes = {};
        scenes.reserve(m_SceneRecords.size());
        for (const auto& [id, _] : m_SceneRecords)
        {
            scenes.push_back(id);
        }
        return scenes;
    }

    void World::DestroyScene(const Id& scene)
    {
        UnloadScene(scene);
        ProcessAllPending();
        m_SceneRecords.erase(scene);
    }

    void World::SetEntityScene(const Id& entity,
                               const Id& scene)
    {
        auto it = m_IdMetaMap.find(entity);
        if (entity == InvalidEntity || it == m_IdMetaMap.end())
        {
            return;
        }

        it->second.scene = scene;
    }

    std::shared_ptr<asset::binary::Database> World::CreatePrefabDatabaseFromEntity(Id entity)
    {
        Prefab prefab = {};

        auto db = asset::binary::Database::Create(false);
        auto type = reflect::TypeResolver<Prefab>::Get();
        db->SetRootStruct(db->GetOrCreateStruct(type->GetTypeName(nullptr), type->GetStructLayout(nullptr)));

        std::vector<Id> entities = { entity };
        GetChildrenRecursive(entities, entity);

        uint64_t entityCounter = 1;
        std::map<Id, uint64_t> entityMap = {};
        for (const Id& prefabEntity : entities)
        {
            entityMap.insert(std::make_pair(prefabEntity.id, entityCounter++));
        }

        PrefabEntity& entityData = prefab.m_Entities.emplace_back();
        entityData.entity = entityMap.at(entity.id);
        entityData.name = *entity.name;
        entityData.flags = *entity.flags;
        for (const auto& child : GetChildren(entity))
        {
            entityData.children.push_back(entityMap.at(child.id));
        }

        EntityRecord& record = m_EntityRecords.at(entity);
        Archetype* archetype = record.archetype;
        for (const Id& compType : archetype->typeVector)
        {
            auto* compData = GetComponent(entity, compType);
            entityData.components.push_back(static_cast<Component*>(compData));
        }

        SerialiseEntityChildren(entity, entityMap, prefab);

        auto root = db->GetRoot();
        type->Serialize(&prefab, root, {});

        return db;
    }

    Prefab World::CreatePrefabFromEntity(Id entity)
    {
        auto db = CreatePrefabDatabaseFromEntity(entity);
        return CreatePrefabFromDatabase(db);
    }

    Prefab World::CreatePrefabFromDatabase(const std::shared_ptr<asset::binary::Database>& db)
    {
        Prefab prefab = {};
        auto type = reflect::TypeResolver<Prefab>::Get();
        auto root = db->GetRoot();
        type->Deserialize(&prefab, root, {});

        return prefab;
    }

    void World::SerialiseEntityChildren(const Id& entity,
                                        const std::map<Id, uint64_t>& entityMap,
                                        Prefab& prefab)
    {
        for (const auto& child : GetChildren(entity))
        {
            PrefabEntity& childData = prefab.m_Entities.emplace_back();
            childData.entity = entityMap.at(child.id);
            childData.name = *child.name;
            childData.flags = *child.flags;
            for (const auto& innerChild : GetChildren(child))
            {
                childData.children.push_back(entityMap.at(innerChild.id));
            }

            EntityRecord& record = m_EntityRecords.at(child);
            Archetype* archetype = record.archetype;
            for (const Id& compType : archetype->typeVector)
            {
                auto* compData = GetComponent(child, compType);
                childData.components.push_back(static_cast<Component*>(compData));
            }

            SerialiseEntityChildren(child, entityMap, prefab);
        }
    }

    NewPrefab World::InstantiatePrefab(const Id& scene,
                                const Prefab& prefab,
                                const math::Vec3* pos,
                                const math::Vec3* rot,
                                const math::Vec3* scale,
                                bool unlink)
    {
        NewPrefab ret = {};
        std::unordered_map<uint64_t, Id> idRemap = {};

        // A prefab made from a child entity has no root, so must not be recorded or flagged as a prefab instance.
        const bool hasRoot = std::ranges::any_of(prefab.m_Entities, [](const auto& prefabEntity)
        {
            return std::ranges::any_of(prefabEntity.components, [](Component* component)
            {
                return component->GetStaticComponentId() == components::RootComponent::GetComponentId();
            });
        });

        for (const auto& prefabEntity : prefab.m_Entities)
        {
            auto newId = CreateEntity(scene, prefabEntity.name);

            idRemap[prefabEntity.entity] = newId;
            auto& meta = m_IdMetaMap[newId];
            meta.flags = prefabEntity.flags;
            if (hasRoot)
            {
                bits::SetFlag(meta.flags, IdFlags::PrefabEntity);
            }

            // The transform overrides place the prefab, children keep their offsets from it.
            const bool isRoot = std::ranges::any_of(prefabEntity.components, [](Component* component)
            {
                return component->GetStaticComponentId() == components::RootComponent::GetComponentId();
            });

            for (auto* component : prefabEntity.components)
            {
                if (component->GetStaticComponentId() == components::RootComponent::GetComponentId())
                {
                    ret.entity = newId;
                    continue;
                }

                auto* reflect = component->GetReflectType();
                void* tempData = TempStore().AllocUninitialized<Component>(reflect->size);
                reflect->inplace_copy_constructor(tempData, component);
                if (isRoot && component->GetStaticComponentId() == components::TransformComponent::GetComponentId())
                {
                    auto* transform = static_cast<components::TransformComponent*>(tempData);
                    if (pos)
                        transform->pos = *pos;
                    if (rot)
                        transform->rot = *rot;
                    if (scale)
                        transform->scale = *scale;
                }
                ret.AddComponent(newId, component->GetStaticComponentId(), tempData);
                QueuePendingComponent(newId, component->GetStaticComponentId(), tempData);
            }
        }

        for (const auto& prefabEntity : prefab.m_Entities)
        {
            const auto& remappedEntity = idRemap[prefabEntity.entity];
            for (auto child : prefabEntity.children)
            {
                AddChild(remappedEntity, idRemap[child]);
            }
        }

        if (!hasRoot && !prefab.m_Entities.empty())
        {
            ret.entity = idRemap[prefab.m_Entities.front().entity];
        }

#if SPARK_EDITOR
        auto* editor = Application::Get()->GetEditor();
        if (scene != editor->GetEditorScene() && scene != m_DefaultScene)
        {
            m_EntitiesChangedThisFrame = true;
        }
        if (hasRoot && !unlink && scene != editor->GetModeManager().GetAssetScene())
#else
        if (hasRoot)
#endif
        {
            RenameEntity(ret.entity, prefab.GetName());
        }
        if (hasRoot)
        {
            m_SceneRecords.at(scene).prefabs.push_back({ prefab.m_Path, ret.entity });
            auto& entities = m_SceneRecords.at(scene).prefabs.back().entities;
            for (const auto& prefabEntity : prefab.m_Entities)
            {
                entities.push_back(idRemap.at(prefabEntity.entity));
            }
        }

        if (unlink)
        {
            UnlinkPrefab(ret.entity);
        }
        return ret;
    }

    NewPrefab World::InstantiatePrefab(const Id& scene,
                                const std::shared_ptr<Prefab>& prefab,
                                const math::Vec3* pos,
                                const math::Vec3* rot,
                                const math::Vec3* scale,
                                bool unlink)
    {
        return InstantiatePrefab(scene, *prefab.get(), pos, rot, scale, unlink);
    }

    const PrefabRecord* World::FindPrefabRecord(const Id& entity) const
    {
        for (const auto& scene : m_SceneRecords | std::views::values)
        {
            const auto it = std::ranges::find_if(scene.prefabs, [&entity](const PrefabRecord& record) { return record.entity == entity; });
            if (it != scene.prefabs.end())
            {
                return &*it;
            }
        }
        return nullptr;
    }

    void World::UnlinkPrefab(const Id& entity)
    {
        bits::UnsetFlag(*entity.flags, IdFlags::PrefabEntity);
        for (const auto& child : GetChildren(entity))
        {
            UnlinkPrefab(child);
        }

        if (HasComponent<components::RootComponent>(entity))
        {
            auto& prefabs = m_SceneRecords.at(*entity.scene).prefabs;
            auto [first, last] = std::ranges::remove_if(prefabs, [entity](const PrefabRecord& record){ return record.entity == entity; });
            prefabs.erase(first, last);
        }
    }

    const asset::AssetReference<Prefab>& World::GetPrefabForEntity(const Id& prefab)
    {
        auto it = std::ranges::find_if(m_SceneRecords.at(*prefab.scene).prefabs, [prefab](const PrefabRecord& record){ return record.entity == prefab; });
        return it->prefab;
    }

#if SPARK_EDITOR
    void World::SaveSceneToTemp(const Id& id)
    {
        const auto it = m_SceneRecords.find(id);
        if (it != m_SceneRecords.end())
        {
            const auto& record = it->second;
            const auto lastSlashIndex = record.path.find_last_of("/");
            auto fileName = record.path.substr(lastSlashIndex + 1);
            SaveScene(it->first, std::format("/tmp/editor_scene_{}", fileName), {}, {}, true);
        }
    }

    Id World::ReloadSceneFromTemp(const Id& id)
    {
        std::string fileName = {};
        const auto it = m_SceneRecords.find(id);
        if (it != m_SceneRecords.end())
        {
            const auto lastSlashIndex = it->second.path.find_last_of("/");
            fileName = it->second.path.substr(lastSlashIndex + 1);
            DestroyScene(id);
        }
        return LoadScene(std::format("/tmp/editor_scene_{}", fileName));
    }

    std::vector<std::pair<Id, reflect::Class*>> World::GetAllComponentTypes()
    {
        std::vector<std::pair<Id, reflect::Class*>> ret ={};
        ret.reserve(m_ComponentRecords.size());
        for (const auto& [id, comp] : m_ComponentRecords)
        {
            if (id != InvalidEntity && comp.type != nullptr)
            {
                ret.push_back(std::make_pair(id, comp.type));
            }
        }

        std::ranges::sort(ret, [](const std::pair<Id, reflect::Class*>& a, const std::pair<Id, reflect::Class*>& b)
        {
            return a.second->name < b.second->name;
        });

        return ret;
    }
#endif

    void World::UnloadDefaultScene()
    {
        UnloadScene(GetDefaultScene());
    }

    void World::SaveScene(const Id& scene, const std::string& path, const math::Vec3& editorCameraPos, const math::Vec3& editorCameraDir, bool binary)
    {
        auto it = m_SceneRecords.find(scene);
        if (!SPARK_VERIFY(it != m_SceneRecords.end()))
        {
            return;
        }

        auto db = asset::binary::Database::Create(false);
        auto type = reflect::TypeResolver<SceneSaveData>::Get();
        db->SetRootStruct(db->GetOrCreateStruct(type->GetTypeName(nullptr), type->GetStructLayout(nullptr)));
        SceneSaveData saveData = {};
        saveData.m_EditorCameraPos = editorCameraPos;
        saveData.m_EditorCameraRot = editorCameraDir;

        uint64_t entityCounter = 0;
        std::map<Id, uint64_t> entityMap = {};
        for (const Id& entity : it->second.entities)
        {
            entityMap.insert(std::make_pair(entity.id, entityCounter++));
        }
        std::unordered_map<uint64_t, uint64_t> prefabIndices = {};
        for (const Id& entity : it->second.entities)
        {
            if (bits::GetFlag(*entity.flags, IdFlags::PrefabEntity))
            {
                if (!HasComponent<components::RootComponent>(entity))
                {
                    continue;
                }

                auto recordIt = std::ranges::find_if(it->second.prefabs, [entity](const PrefabRecord& record){ return record.entity == entity; });
                if (SPARK_VERIFY(recordIt != it->second.prefabs.end()))
                {
                    ScenePrefabData prefabData = {};
                    prefabData.prefab = recordIt->prefab;
                    if (const auto* transform = GetComponent<components::TransformComponent>(entity))
                    {
                        prefabData.pos = transform->pos;
                        prefabData.rot = transform->rot;
                        prefabData.scale = transform->scale;
                    }
                    if (const auto* rect = GetComponent<ui::components::RectTransformComponent>(entity))
                    {
                        prefabData.hasRect = true;
                        prefabData.anchors = rect->anchors;
                        prefabData.minX = rect->minX;
                        prefabData.minY = rect->minY;
                        prefabData.maxX = rect->maxX;
                        prefabData.maxY = rect->maxY;
                    }
                    prefabIndices.emplace(entity.id, saveData.m_Prefabs.size());
                    saveData.m_Prefabs.emplace_back(prefabData);
                }
            }
            else
            {
                SceneEntityData entityData = {};
                entityData.entity = entityMap.at(entity.id);
                entityData.name = *entity.name;
                entityData.flags = *entity.flags;
                for (const auto& child : GetChildren(entity))
                {
                    entityData.children.push_back(entityMap.at(child.id));
                }

                EntityRecord& record = m_EntityRecords.at(entity);
                Archetype* archetype = record.archetype;
                for (const Id& compType : archetype->typeVector)
                {
                    auto* compData = GetComponent(entity, compType);
                    entityData.components.push_back(static_cast<Component*>(compData));
                }

                saveData.m_Entities.push_back(entityData);
            }
        }

        std::vector<int32_t> savedIndices = {};
        for (SceneOutlineItem item : it->second.outline)
        {
            bool keep = item.parent < 0 ||
                (item.parent < static_cast<int32_t>(savedIndices.size()) && savedIndices[item.parent] >= 0);
            if (keep && !item.isFolder)
            {
                const auto prefabIt = prefabIndices.find(item.entity);
                const auto entityIt = entityMap.find(item.entity);
                if (prefabIt != prefabIndices.end())
                {
                    item.entity = prefabIt->second;
                    item.isPrefab = true;
                }
                else if (entityIt != entityMap.end() && !bits::GetFlag(*entityIt->first.flags, IdFlags::PrefabEntity))
                {
                    item.entity = entityIt->second;
                }
                else
                {
                    keep = false;
                }
            }

            if (!keep)
            {
                savedIndices.push_back(-1);
                continue;
            }

            item.parent = item.parent < 0 ? -1 : savedIndices[item.parent];
            savedIndices.push_back(static_cast<int32_t>(saveData.m_Outline.size()));
            saveData.m_Outline.push_back(item);
        }

        auto root = db->GetRoot();
        type->Serialize(&saveData, root, {});

        if (binary)
        {
            db->Save(path);
#if SPARK_EDITOR
            asset::AssetManager::Get()->ForceReloadAsset(path, SceneSaveData::GetReflection());
#endif
        }
        else
        {
            auto json = db->ToJson();
            io::VFS::Get().WriteText(path, json.dump(4));
        }


    }

    void RecurseWidgetChildren(World* world, const Id& entity, nlohmann::ordered_json& parentJson)
    {
        for (const auto& child: world->GetChildren(entity))
        {
            if (world->HasComponent<ui::components::RectTransformComponent>(child))
            {
                const auto rectTransform = world->GetComponent<ui::components::RectTransformComponent>(child);
                const auto db = reflect::SerialiseType<ui::components::RectTransformComponent>(rectTransform);
                nlohmann::ordered_json json;
                auto dbJson = db->ToJson();
                json["id"] = child.id;
                json["name"] = child.name->data();
                json["rect"] = dbJson["root"];
                RecurseWidgetChildren(world, child, json);
                parentJson["children"].push_back(json);
            }
        }
    }

    void World::RebuildSystemUpdateGroups(std::vector<std::vector<Id>>& updateGroups,
                                          std::unordered_map<Id, SystemRecord>& systems,
                                          std::function<bool(System*)>&& predicate)
    {
        updateGroups.clear();
        const auto maxGroupSize = threads::ThreadPool::Get().GetEcsThreadCount();

        std::unordered_map<Id, std::map<Id, ComponentMutability>> usedComponents;
        std::unordered_map<Id, size_t> updateGroupLookup;
        for (const auto& [id, systemRecord]: systems)
        {
            if (systemRecord.instance)
            {
                if (predicate(systemRecord.instance))
                {
                    auto& map = usedComponents.insert(std::make_pair(id, std::map<Id, ComponentMutability>())).first->second;
                    // TODO not taking variant components into account here
                    for (const auto& usedComp : systemRecord.instance->GetDeclaration().componentUsage)
                    {
                        map[usedComp.id] = usedComp.mutability;
                    }
                    for (const auto& usedComp : systemRecord.instance->GetDeclaration().singletonComponentUsage)
                    {
                        map[usedComp.id] = usedComp.mutability;
                    }
                }
            }
        }

        SystemSorter sorter = {};
        auto sortedSystems = sorter.Sort(systems);

        for (const auto& [id, record] : sortedSystems)
        {
            if (record.instance && predicate(record.instance))
            {
                bool systemAdded = false;
                for (size_t i = 0; i < updateGroups.size(); ++i)
                {
                    auto& updateGroup = updateGroups[i];
                    if (updateGroup.size() >= maxGroupSize)
                    {
                        continue;
                    }

                    bool blockedOnDependency = false;
                    for (Id dependency: record.instance->GetDeclaration().dependencies)
                    {
                        if (SPARK_VERIFY(updateGroupLookup.contains(dependency) || !predicate(systems[dependency].instance), "Dependency has not been assigned an update group!")
                            && updateGroupLookup[dependency] >= i)
                        {
                            blockedOnDependency = true;
                            break;
                        }
                    }

                    if (blockedOnDependency)
                    {
                        continue;
                    }

                    bool conflict = false;
                    for (Id other_id: updateGroup)
                    {
                        const auto& usedComps = usedComponents[id];
                        conflict = std::ranges::any_of(usedComponents[other_id],
                                                       [usedComps](
                                                   const std::pair<Id, ComponentMutability>& compId)
                                                       {
                                                           return usedComps.contains(compId.first)
                                                                  && (compId.second == ComponentMutability::Mutable ||
                                                                      usedComps.at(compId.first) ==
                                                                      ComponentMutability::Mutable);
                                                       });

                        if (conflict)
                        {
                            break;
                        }
                    }

                    if (!conflict)
                    {
                        systemAdded = true;
                        updateGroup.push_back(id);
                        updateGroupLookup[id] = i;
                        break;
                    }
                }

                if (!systemAdded)
                {
                    updateGroups.push_back({id});
                    updateGroupLookup[id] = updateGroups.size() - 1;
                }
            }
        }
    }

    bool World::IsChildOf(const Id& entity, const Id& parent) const
    {
        return GetParent(entity) == parent;
    }

    void World::DestroyObserver(const Id& id)
    {
        auto guard = std::lock_guard(m_ObserverMutex);
        for (auto& kvp: m_Observers | std::views::values)
        {
            if (kvp.contains(id))
            {
                kvp.erase(id);
                break;
            }
        }
    }

    const std::string* World::GetName(const uint64_t id) const
    {
        if (id == InvalidEntity || !m_IdMetaMap.contains(id))
        {
            return nullptr;
        }

        return &m_IdMetaMap.at(id).name;
    }

    int32_t* World::GetFlags(const uint64_t id)
    {
        if (id == InvalidEntity || !m_IdMetaMap.contains(id))
        {
            return nullptr;
        }

        return &m_IdMetaMap.at(id).flags;
    }

    const Id* World::GetScene(const uint64_t id) const
    {
        if (id == InvalidEntity || !m_IdMetaMap.contains(id))
        {
            return nullptr;
        }

        return &m_IdMetaMap.at(id).scene;
    }

    void World::CollectArchetypes(const std::vector<ComponentUsage>& components,
                                  const VariantComponentUsage& variantComponent,
                                  std::vector<QueryArchetype>& archetypes)
    {
        Type type = {};
        for (const auto& comp: components)
        {
            type.set(comp.id - 1);
        }

        auto comps = variantComponent.components;
        if (comps.empty())
        {
            comps.emplace_back(NullComponentType::GetComponentId());
        }
        for (const auto& variantUsage : comps)
        {
            Type type_copy = type;
            if (variantUsage != InvalidEntity)
            {
                type_copy.set(variantUsage - 1);
            }

            for (const auto& compId: components)
            {
                if (m_ComponentRecords.contains(compId.id))
                {
                    auto& compRecord = m_ComponentRecords.at(compId.id);
                    for (const auto& archetypeId: compRecord.archetypeRecords | std::views::keys)
                    {
                        auto& archetype = m_Archetypes.at(archetypeId);

                        if (!(type_copy & ~archetype.type).none())
                        {
                            continue;
                        }

                        const auto queryArchetypeId = archetype.id;
                        auto it = std::ranges::find_if(archetypes, [queryArchetypeId](const QueryArchetype& queryType)
                        {
                            return queryType.archetype->id == queryArchetypeId;
                        });

                        if (it != archetypes.end())
                        {
                            continue;
                        }

                        archetypes.emplace_back(QueryArchetype{ &archetype, variantUsage });
                    }
                }
            }
        }
    }

    bool World::ValidateHierarchyQuery(const System* system,
                                   const HeirachyQueryDeclaration& declaration)
    {
        const auto& systemDec = system->GetDeclaration();
        for (const auto& comp: declaration.componentUsage)
        {
            auto compIt = std::ranges::find_if(systemDec.componentUsage, [comp](const ComponentUsage& usage) { return usage.id == comp.id; });
            auto childIt = std::ranges::find_if(systemDec.childQuerys, [comp](const ComponentUsage& usage) { return usage.id == comp.id; });
            if (!SPARK_VERIFY((compIt != systemDec.componentUsage.end() && comp.mutability <= compIt->mutability) ||
                                ((childIt != systemDec.childQuerys.end() && comp.mutability <= childIt->mutability))))
            {
                return false;
            }
        }

        return true;
    }

    void World::RunOnAllSystems(const std::function<void(const Id&)>& func,
                                const std::vector<std::vector<Id>>& systems,
                                const bool parallel,
                                const bool processPending)
    {
        SPARK_PROFILE_BEGIN_BLOCK("World::RunOnAllSystems");

        for (const auto& updateGroup: systems)
        {
            m_Running = true;
            if (parallel)
            {
                auto& threadPool = threads::ThreadPool::Get();
                const auto laneCount = threadPool.GetEcsThreadCount();
                auto group = threadPool.CreateJobGroup();

                for (size_t index = 0; index < updateGroup.size(); ++index)
                {
                    if (const auto lane = index % laneCount; lane != 0)
                    {
                        threadPool.SubmitToEcsWorker(group, lane - 1, [&func, systemId = updateGroup[index]]
                        {
                            func(systemId);
                        });
                    }
                }
                for (size_t index = 0; index < updateGroup.size(); index += laneCount)
                {
                    threadPool.RunInline(group, [&func, systemId = updateGroup[index]]
                    {
                        func(systemId);
                    });
                }
                threadPool.Wait(group);
            }
            else
            {
                std::ranges::for_each(updateGroup,
                                      func);
            }
            m_Running = false;

            if (processPending)
            {
                ProcessAllPending();
            }
        }
    }

    void World::DestroyEntity(const Id& entity)
    {
        auto guard = std::lock_guard(m_EntityMutex);
        if (!std::ranges::contains(m_PendingEntityDeletions, entity))
        {
            m_PendingEntityDeletions.push_back(entity);
        }
    }

    Id World::DuplicateEntity(const Id& entity)
    {
        SPARK_ASSERT(!m_Running, "Duplicating while ecs running not currently supported.");
        Id newEntity = CreateEntity(*entity.scene, *entity.name + " (Copy)");
        auto comps = m_EntityRecords.at(entity).archetype->typeVector;
        std::erase(comps, components::RootComponent::GetComponentId());
        Type type = m_EntityRecords.at(newEntity).archetype->type;
        for (const auto& comp : comps)
        {
            type.set(comp - 1);
        }
        MoveEntityToType(newEntity, type);

        const auto& record = m_EntityRecords.at(newEntity);
        for (const auto& comp : comps)
        {
            const auto& compInfo = m_ComponentRecords.at(comp);
            auto& componentList = record.archetype->components.at(compInfo.archetypeRecords.at(record.archetype->id));
            // Read the source after the move, which may have reallocated the storage it lives in.
            compInfo.type->inplace_copy_constructor(componentList.GetComponent(record.entity_idx), GetComponent(entity, comp));
            componentList.CommitComponent();
        }

        if (entity.HasFlag(IdFlags::Replicated))
        {
            bits::SetFlag(*newEntity.flags, IdFlags::Replicated);
        }

        DuplicateChildren(entity, newEntity);

        return newEntity;
    }

    void World::DuplicateChildren(const Id& entity,
        const Id& newEntity)
    {
        for (const auto& child : GetChildren(entity))
        {
            Id newChild = DuplicateEntity(child);
            AddChild(newEntity, newChild);
            DuplicateChildren(child, newChild);
        }
    }

    std::vector<Id> World::GetEntities() const
    {
        return ::se::util::ToKeyArray<Id>(m_EntityRecords);
    }

    std::vector<Id> World::GetRootEntities()
    {
        std::vector<Id> ret = {};
        RunQuery({ ComponentUsage(components::RootComponent::GetComponentId(), ComponentMutability::Immutable) },
            {},
             {},
            [&ret](const QueryResults& result)
            {
                ForEachArcheType(result, UpdateMode::SingleThreaded, false, [&ret](const SystemUpdateData& updateData)
                {
                    const auto& entities = updateData.GetEntities();
                    ret.reserve(ret.size() + entities.size());
                    ret.insert(ret.end(), entities.begin(), entities.end());
                });

            });

        return ret;
    }

#if SPARK_EDITOR
    void World::SetUIVisibility(bool visible)
    {
        SPARK_ASSERT(!m_Running);

        auto editor = Application::Get()->GetEditor();

        const std::vector dec = {
            ComponentUsage(components::RootComponent::GetComponentId(), ComponentMutability::Immutable),
            ComponentUsage(ui::components::WidgetComponent::GetComponentId(), ComponentMutability::Mutable)
        };
        RunQuery(dec,
            {},
             {},
            [this, visible, editor](const QueryResults& result)
            {
                ForEachArcheType(result, UpdateMode::SingleThreaded, false, [this, visible, editor](const SystemUpdateData& updateData)
                {
                    const auto& entities = updateData.GetEntities();
                    auto* widgets = updateData.GetComponentArray<ui::components::WidgetComponent>();

                    for (size_t i = 0; i < entities.size(); ++i)
                    {
                        const auto& entity = entities[i];
                        if (*entity.scene != editor->GetEditorScene() &&
                            *entity.scene != m_DefaultScene)
                        {
                            auto& widget = widgets[i];
                            widget.dirty = true;
                            widget.parentVisibility = visible ? ui::Visibility::Visible : ui::Visibility::Collapsed;
                            widget.parentUpdateEnabled = visible;
                        }
                    }
                });
            });
    }
#endif

    void* World::AddComponent(const Id& entity,
        const Id& comp,
        reflect::Type* type)
    {
        auto guard = std::lock_guard(m_ComponentMutex);

        if (!SPARK_VERIFY(!HasComponent(entity, comp)))
        {
            return nullptr;
        }

        void* tempComp = TempStore().Alloc(type);
        GetPendingChanges(entity).added.emplace_back(comp, tempComp);
        return tempComp;
    }

    void World::AddChildCommon(const Id& entity,
        const Id& childEntity)
    {
        if (!HasComponent<components::ParentComponent>(entity))
        {
            AddComponent<components::ParentComponent>(entity);
        }
        else if (const auto changes = m_PendingComponentChanges.find(entity); changes != m_PendingComponentChanges.end())
        {
            std::erase(changes->second.removed, components::ParentComponent::GetComponentId());
        }

        if (!HasComponent<components::RootComponent>(entity) && GetParent(entity) == InvalidEntity)
        {
            AddComponent<components::RootComponent>(entity);
        }

        if (HasComponent<components::RootComponent>(childEntity))
        {
            RemoveComponent<components::RootComponent>(childEntity);
        }

        m_EntityRecords.at(childEntity).parent = entity;
    }


    void World::AddChild(const Id& entity, const Id& childEntity)
    {
        AddChildCommon(entity, childEntity);

        auto& parentRecord =  m_EntityRecords.at(entity);
        parentRecord.children.push_back(childEntity);
    }

    void World::InsertChild(const Id& entity,
                  const Id& childEntity,
                  size_t index)
    {
        AddChildCommon(entity, childEntity);

        auto& parentRecord =  m_EntityRecords.at(entity);
        parentRecord.children.insert(parentRecord.children.begin() + index, childEntity);
    }

    void World::RemoveChild(const Id& entity, const Id& childEntity)
    {
        auto& parentRecord = m_EntityRecords.at(entity);
        auto [first, last] = std::ranges::remove(parentRecord.children, childEntity);
        parentRecord.children.erase(first, last);

        if (HasComponent<components::ParentComponent>(entity) && parentRecord.children.empty())
        {
            RemoveComponent<components::ParentComponent>(entity);
        }

        m_EntityRecords.at(childEntity).parent = InvalidEntity;
    }

    void World::ProcessPendingComponents()
    {
        SPARK_PROFILE_BEGIN_BLOCK("World::ProcessPendingComponents");
        // Taken first, so that changes made by observers are queued for the next call.
        const auto entities = std::move(m_PendingComponentEntities);
        m_PendingComponentEntities.clear();
        auto changes = std::move(m_PendingComponentChanges);
        m_PendingComponentChanges.clear();
        memory::Arena& applyingStore = TempStore();
        m_CurrentTempStore = 1 - m_CurrentTempStore;

        SPARK_PROFILE_BEGIN_BLOCK(profiling::Profiler::Get().IsRecording()
            ? std::format("ProcessPendingComponents::Apply entities={}", entities.size())
            : std::string{});
        for (const auto& entity: entities)
        {
            if (const auto it = changes.find(entity); it != changes.end())
            {
                ApplyPendingChanges(entity, it->second);
            }
        }
        applyingStore.Reset();
        SPARK_PROFILE_END_BLOCK
        SPARK_PROFILE_BEGIN_BLOCK("ProcessPendingComponents::NotifyAdded");

        for (const auto& entity: entities)
        {
            const auto it = changes.find(entity);
            if (it == changes.end())
            {
                continue;
            }

            for (const auto& comp: it->second.added | std::views::keys)
            {
                if (m_Observers.contains(comp))
                {
                    for (const auto& val: m_Observers.at(comp) | std::views::values)
                    {
                        val->Added(entity, GetComponent(entity, comp));
                    }
                }
            }
        }
    }

    void World::ProcessPendingSystems()
    {
        SPARK_PROFILE_BEGIN_BLOCK("World::ProcessPendingSystems");
        ProcessPendingEngineSystems();
        ProcessPendingAppSystems();
    }

    void World::ProcessPendingSystems(std::vector<std::pair<Id, SystemDeclaration>>& pendingCreations,
                                      std::vector<Id>& pendingDeletions,
                                      std::unordered_map<Id, SystemRecord>& systemRecords,
                                      SystemGroups& systemGroups)
    {
        const bool shouldRebuildUpdateGroups = !pendingCreations.empty() || !pendingDeletions.empty(); {
            auto safeCopy = pendingCreations;
            pendingCreations.clear();
            for (const auto& [systemId, relationships]: safeCopy)
            {
                CreateSystemInternal(systemRecords, systemId, relationships);
                systemRecords.at(systemId).instance->Init();
            }
        } {
            const auto safeCopy = pendingDeletions;
            pendingDeletions.clear();
            for (Id system: safeCopy)
            {
                systemRecords.at(system).instance->Shutdown();
                DestroySystemInternal(systemRecords, system);
            }
        }

        if (shouldRebuildUpdateGroups)
        {
            RebuildSystemUpdateGroups(systemGroups.update, systemRecords, [](const System* system){ return system->ImplementsUpdateMethod(); });
            RebuildSystemUpdateGroups(systemGroups.fixedUpdate, systemRecords, [](const System* system){ return system->ImplementsFixedUpdateMethod(); });
            RebuildSystemUpdateGroups(systemGroups.simulate, systemRecords, [](const System* system){ return system->ImplementsSimulateMethod(); });
            RebuildSystemUpdateGroups(systemGroups.lateUpdate, systemRecords, [](const System* system){ return system->ImplementsLateUpdateMethod(); });
            RebuildSystemUpdateGroups(systemGroups.render, systemRecords, [](const System* system){ return system->ImplementsRenderMethod(); });
        }
    }

    void World::ProcessPendingAppSystems()
    {
        ProcessPendingSystems(m_PendingAppSystemCreations, m_PendingAppSystemDeletions, m_AppSystems,
                              m_AppSystemGroups);
    }

    void World::ProcessPendingEngineSystems()
    {
        ProcessPendingSystems(m_PendingEngineSystemCreations, m_PendingEngineSystemDeletions, m_EngineSystems,
                              m_EngineSystemGroups);
    }

    void World::CreateSystemInternal(std::unordered_map<Id, SystemRecord>& systemMap,
                                     const Id& system,
                                     const SystemDeclaration& pendingSystem)
    {
        if (SPARK_VERIFY(systemMap.contains(system) && systemMap.at(system).instance == nullptr))
        {
            auto& record = systemMap.at(system);
            record.instance = static_cast<System*>(record.type->heap_constructor());
            record.instance->m_Declaration = pendingSystem;
        }
    }

    void World::DestroySystemInternal(std::unordered_map<Id, SystemRecord>& systemMap,
                                      const Id& system)
    {
        if (SPARK_VERIFY(systemMap.contains(system)))
        {
            const auto& systemRecord = systemMap.at(system);
            delete systemRecord.instance;
            systemMap.erase(system);
        }
    }

    Id World::NewObserver()
    {
        return m_ObserverCounter++;
    }

    Id World::RecycleObserver()
    {
        const auto id = m_FreeObservers.back();
        m_FreeObservers.pop_back();

        return id;
    }

    void World::ApplyPendingChanges(const Id& entity, const PendingComponentChanges& changes)
    {
        const auto it = m_EntityRecords.find(entity);
        if (it == m_EntityRecords.end())
        {
            return;
        }

        EntityRecord& record = it->second;
        Type type = record.archetype->type;
        for (const auto& comp: changes.removed)
        {
            NotifyComponentRemoved(entity, comp);
            type.set(comp - 1, false);
        }
        for (const auto& comp: changes.added | std::views::keys)
        {
            type.set(comp - 1);
        }

        MoveEntityToType(entity, type);

        SPARK_PROFILE_BEGIN_BLOCK("ApplyPendingChanges::Construct");
        for (const auto& [comp, tempData]: changes.added)
        {
            const auto& compInfo = m_ComponentRecords.at(comp);
            auto& componentList = record.archetype->components.at(compInfo.archetypeRecords.at(record.archetype->id));
            void* compData = componentList.GetComponent(record.entity_idx);
            if (tempData)
            {
                compInfo.type->inplace_move_constructor(compData, tempData);
            }
            else
            {
                compInfo.type->inplace_constructor(compData);
            }
            componentList.CommitComponent();
        }
    }

    // The caller must construct and commit any components that the new type adds.
    void World::MoveEntityToType(const Id& entity, const Type& type)
    {
        EntityRecord& record = m_EntityRecords.at(entity);
        if (record.archetype->type == type)
        {
            return;
        }

        Archetype* nextArchetype = GetArchetype(type, true);
        record.entity_idx = MoveEntity(entity, record.archetype, record.entity_idx, nextArchetype);
        record.archetype = nextArchetype;
    }

    void World::NotifyComponentRemoved(const Id& entity, const Id& comp)
    {
        if (m_Observers.contains(comp))
        {
            void* data = GetComponent(entity, comp);
            for (const auto& val: m_Observers.at(comp) | std::views::values)
            {
                val->Removed(entity, data);
            }
        }
    }

    void World::ProcessPendingEntityDeletions()
    {
        SPARK_PROFILE_FUNCTION();
        const auto safeCopy = m_PendingEntityDeletions;
        m_PendingEntityDeletions.clear();
        DestroyEntitiesInternal(safeCopy);
    }

    void World::AddPendingSignal(std::function<void()>&& signal)
    {
        auto lock = std::lock_guard(m_SignalMutex);
        m_PendingSignals.push_back(std::move(signal));
    }

    Id World::CreateScene(const std::string& name)
    {
        uint64_t sceneId;
        if (!m_FreeEntities.empty())
        {
            sceneId = RecycleEntity();
        }
        else
        {
            sceneId = NewEntity();
        }

        if (sceneId == InvalidEntity)
        {
            SPARK_ASSERT(false, "Max number of scenes reached.");
            return InvalidEntity;
        }

        if (m_DefaultScene == InvalidEntity)
        {
            m_DefaultScene = sceneId;
        }

        m_IdMetaMap[sceneId] = { name, 0, 0 };
        m_SceneRecords[sceneId] = { };

        return sceneId;
    }

    const std::vector<Id>& World::GetSceneEntities(const Id& scene) const
    {
        return m_SceneRecords.at(scene).entities;
    }

    const std::vector<SceneOutlineItem>& World::GetSceneOutline(const Id& scene) const
    {
        return m_SceneRecords.at(scene).outline;
    }

    void World::SetSceneOutline(const Id& scene, std::vector<SceneOutlineItem> outline)
    {
        m_SceneRecords.at(scene).outline = std::move(outline);
    }

    std::vector<Id> World::GetComponentIds(const Id& entity) const
    {
        const auto it = m_EntityRecords.find(entity);
        if (it == m_EntityRecords.end())
        {
            return {};
        }
        const auto& types = it->second.archetype->typeVector;
        return { types.begin(), types.end() };
    }

    std::vector<std::pair<std::string, Id>> World::GetPrefabInstances() const
    {
        std::vector<std::pair<std::string, Id>> instances;
        for (const auto& [sceneId, scene] : m_SceneRecords)
        {
            for (const auto& record : scene.prefabs)
            {
                instances.emplace_back(record.prefab.GetAssetPath(), record.entity);
            }
        }
        return instances;
    }

    std::vector<std::pair<std::string, Id>> World::GetReplicatedEntities() const
    {
        std::unordered_map<uint64_t, std::string> prefabs;
        for (const auto& [path, entity] : GetPrefabInstances())
        {
            prefabs[entity.id] = path;
        }

        const auto isReplicated = [this](const uint64_t entity)
        {
            const auto it = m_IdMetaMap.find(entity);
            return it != m_IdMetaMap.end() && bits::GetFlag<IdFlags>(it->second.flags, IdFlags::Replicated);
        };

        std::vector<std::pair<std::string, Id>> entities;
        for (const auto& [entity, record] : m_EntityRecords)
        {
            if (!isReplicated(entity))
            {
                continue;
            }

            Id parent = record.parent;
            while (parent != InvalidEntity && !isReplicated(parent))
            {
                parent = GetParent(parent);
            }
            if (parent == InvalidEntity)
            {
                const auto prefab = prefabs.find(entity);
                entities.emplace_back(prefab != prefabs.end() ? prefab->second : std::string(), Id(entity));
            }
        }
        return entities;
    }

    std::optional<std::pair<Id, reflect::Class*>> World::FindComponentType(const std::string_view name) const
    {
        for (const auto& [id, record] : m_ComponentRecords)
        {
            if (record.type && record.type->name == name)
            {
                return std::make_pair(Id(id), record.type);
            }
        }
        return std::nullopt;
    }

    void World::RunSimulationStep(const SystemPass& pass)
    {
        SPARK_PROFILE_FUNCTION();
        RunOnAllSystems([this, &pass](const Id& systemId)
        {
            SPARK_PROFILE_BEGIN_BLOCK(systemId.name->c_str());
            if (auto* system = m_AppSystems[systemId].instance)
            {
                system->Simulate(pass);
            }
        }, m_AppSystemGroups.simulate, true, true);

        RunOnAllSystems([this, &pass](const Id& systemId)
        {
            SPARK_PROFILE_BEGIN_BLOCK(systemId.name->c_str());
            if (auto* system = m_EngineSystems[systemId].instance)
            {
                system->Simulate(pass);
            }
        }, m_EngineSystemGroups.simulate, true, true);

    }

    void World::RefreshTransformParents()
    {
        const Id transformId = components::TransformComponent::GetComponentId();
        for (const auto& [entity, record] : m_EntityRecords)
        {
            if (record.children.empty() || !HasComponent(entity, transformId))
            {
                continue;
            }

            const auto* parent = static_cast<const components::TransformComponent*>(GetComponent(entity, transformId));
            for (const auto& child : record.children)
            {
                if (HasComponent(child, transformId))
                {
                    static_cast<components::TransformComponent*>(GetComponent(child, transformId))->parent = parent;
                }
            }
        }
    }

    const std::vector<Id>& World::GetChildren(const Id& entity) const
    {
        const auto it = m_EntityRecords.find(entity);
        if (it == m_EntityRecords.end())
        {
            static std::vector<Id> empty = {};
            return empty;
        }
        return it->second.children;
    }

    void World::GetChildrenRecursive(std::vector<Id>& vec, const Id& entity) const
    {
        const auto& children = GetChildren(entity);
        vec.insert(vec.end(), children.begin(), children.end());

        for (const auto& child : children)
        {
            GetChildrenRecursive(vec, child);
        }
    }

    Id World::GetParent(const Id& entity) const
    {
        const auto it = m_EntityRecords.find(entity);
        if (it == m_EntityRecords.end())
        {
            return InvalidEntity;
        }
        return it->second.parent;
    }

    void World::RemoveComponent(const Id& entity,
        const Id& comp)
    {
        auto guard = std::lock_guard(m_ComponentMutex);
        if (!SPARK_VERIFY(HasComponent(entity, comp)))
        {
            return;
        }
        if (FindPendingComponent(entity, comp))
        {
            // Not created yet, so just drop it.
            std::erase_if(m_PendingComponentChanges.at(entity).added,
                          [&comp](const auto& pending) { return pending.first == comp; });
            return;
        }

        auto& removed = GetPendingChanges(entity).removed;
        if (!std::ranges::contains(removed, comp))
        {
            removed.push_back(comp);
        }
    }
}
