#include "ecs_fwd.h"

#include "components/RootComponent.h"
#include "engine/Application.h"

namespace se::ecs
{
    Id::Id(uint64_t _id)
        : id(_id)
        , name(Application::Get()->GetWorld() ? Application::Get()->GetWorld()->GetName(id) : nullptr)
        , flags(Application::Get()->GetWorld() ? Application::Get()->GetWorld()->GetFlags(id) : nullptr)
        , scene(Application::Get()->GetWorld() ? Application::Get()->GetWorld()->GetScene(id) : nullptr)
        , generation(_id != InvalidEntity && Application::Get()->GetWorld() ? Application::Get()->GetWorld()->GetGeneration(id) : 0)
    {
    }

    Id::Id(const Id& _id)
        : id(_id.id)
        , name(_id.name)
        , flags(_id.flags)
        , scene(_id.scene)
        , generation(_id.generation)
    {

    }

    Id::Id(Id&& _id)
        : id(_id.id)
        , name(_id.name)
        , flags(_id.flags)
        , scene(_id.scene)
        , generation(_id.generation)
    {
    }

    Id& Id::operator=(const Id& rhs)
    {
        id = rhs.id;
        name = rhs.name;
        flags = rhs.flags;
        scene = rhs.scene;
        generation = rhs.generation;
        return *this;
    }

    bool IsEditorEntity([[maybe_unused]] const Id& entity)
    {
#if SPARK_EDITOR
        auto* app = Application::Get();
        if (!app->HasEditorUI())
        {
            return false;
        }
        auto* world = app->GetWorld();
        auto editor = app->GetEditor();
        if (*entity.scene == editor->GetEditorScene())
        {
            return true;
        }
        bool isPrefabReference = bits::GetFlag(*entity.flags, ecs::IdFlags::PrefabEntity) && !editor->GetModeManager().IsEditingPrefab();
        return isPrefabReference && !world->HasComponent<components::RootComponent>(entity);
#else
        return false;
#endif
    }
}
