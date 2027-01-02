# ECS Overview

- [ECS Overview](#ecs-overview)
  - [Concepts](#concepts)
  - [Entities](#entities)
  - [Components](#components)
    - [Members](#members)
    - [Singleton Components](#singleton-components)
  - [Systems](#systems)
  - [Creating and Destroying](#creating-and-destroying)
  - [Accessing Components](#accessing-components)
  - [Parents and Children](#parents-and-children)
  - [Scenes](#scenes)
  - [Prefabs](#prefabs)
  - [Signals](#signals)
  - [Observers](#observers)
  - [Code Generation](#code-generation)

See also: [Systems](Systems.md), [Networking Overview](NetworkingOverview.md)

Spark games are built with an entity component system (ECS). Data and behaviour are kept apart: components hold data, and systems act on every entity that has the right components.

## Concepts

| Term | Meaning |
|---|---|
| Entity | An id that components are attached to. It has no data or behaviour of its own |
| Component | A struct of data attached to an entity |
| Singleton component | A component that exists once in the world, not on an entity |
| System | A class that runs logic over entities |
| Archetype | All entities with exactly the same set of component types. Their components are stored together in arrays |
| World | Owns all of the above. Get it with `Application::Get()->GetWorld()` |

Adding or removing a component moves the entity to another archetype, which copies its components. For state that changes often, prefer a member on a component over adding and removing a component.

## Entities

An entity is referred to by an `ecs::Id`. The number inside it is reused after the entity is destroyed, so each `Id` also carries a generation that tells the old and new entities apart.

Before using an id that you stored earlier, check `World::IsAlive`. It returns false if the entity was destroyed, even if its number has been reused since.

**Store the whole `ecs::Id`, not just its number.** An `Id` made from a plain `uint64_t` takes the current generation, so it may refer to a different entity than the one you meant.

## Components

A component derives from `ecs::Component` and uses the `SPARK_COMPONENT()` macro. Give every member a default value.

```cpp
#pragma once
#include "engine/ecs/Component.h"

namespace app
{
    struct HealthComponent : se::ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized, Replicated)
        float health = 100.f;

        float timeSinceHit = 0.f;
    };
}
```

Components only hold data. Put logic in a system, or in a util function if several systems share it.

### Members

`SPARK_MEMBER` tells the engine what to do with a member. A member without it is plain runtime state.

| Tag | Effect |
|---|---|
| `Serialized` | Saved in scenes and prefabs |
| `Replicated` | Sent from the server to clients |
| `OwnerAuthority` | Sent from the owning client to the server. Requires `Replicated` |
| `Predicted` | Simulated ahead of the server by the owning client. Requires `Replicated`, and cannot be combined with `OwnerAuthority` |

The last three are covered in the [Networking Overview](NetworkingOverview.md#replicating-members).

### Singleton Components

Use a singleton component for state that belongs to the game rather than an entity, such as a list of pending respawns. It uses the `SPARK_SINGLETON_COMPONENT()` macro instead:

```cpp
struct RespawnComponent : se::ecs::Component
{
    SPARK_SINGLETON_COMPONENT()

    SPARK_MEMBER(Replicated)
    std::vector<PendingRespawn> pendingRespawns;
};
```

Unlike other components, singletons must be added by hand. Do this by overriding `CreateInitialSingletonComponents` in your application:

```cpp
void MyApplication::CreateInitialSingletonComponents()
{
    Application::CreateInitialSingletonComponents();
    m_World.AddSingletonComponent<RespawnComponent>();
}
```

The engine adds its own, including `InputComponent`, `ActiveCameraComponent` and `NetworkSessionComponent`.

## Systems

Systems declare the components they need, and the engine passes them every matching entity. They are covered in full in [Systems](Systems.md).

## Creating and Destroying

```cpp
auto* world = Application::Get()->GetWorld();

const auto entity = world->CreateEntity(world->GetDefaultScene(), "Marker");
auto* transform = world->AddComponent<ecs::components::TransformComponent>(entity);
transform->pos = position;

world->RemoveComponent<ecs::components::MeshComponent>(other);
world->DestroyEntity(other);
```

These can be called from a system. The entity id is valid immediately, but the rest is queued, and applied between groups of systems:

- Systems do not see an added component until it has been applied.
- The pointer returned by `AddComponent` is for filling in the new component. Do not keep it, as the component is moved when it is applied.
- A destroyed entity, or a removed component, is still there until the change is applied.
- Destroying an entity also destroys its children.

## Accessing Components

Inside a system, use the components that it declared. See [Declaring Components](Systems.md#declaring-components).

Outside of systems, such as in a signal handler, use the world:

```cpp
if (world->IsAlive(entity) && world->HasComponent<HealthComponent>(entity))
{
    world->GetComponent<HealthComponent>(entity)->health -= 10.f;
}
```

- **`World::GetComponent<T>` and `World::GetSingletonComponent<T>` fail while systems run.** Declare the component instead, or use a [hierarchy query](Systems.md#querying-parents-and-children).
- Component pointers stop being valid when entities are added, removed or changed. Store an `ecs::Id`, not a pointer.

## Parents and Children

```cpp
world->AddChild(parent, child);
```

A child's `TransformComponent` is relative to its parent, and its `worldTransform` is calculated by the engine. See [Transforms](Systems.md#transforms).

The engine maintains two components to describe the hierarchy. Do not add or remove them yourself:

- `ParentComponent` is on every entity with children.
- `RootComponent` is on every entity without a parent.

Use `World::GetParent` and `World::GetChildren` to walk the hierarchy, or [hierarchy queries](Systems.md#querying-parents-and-children) from inside a system.

## Scenes

Every entity belongs to a scene. Maps made in the editor are loaded as scenes:

```cpp
world->UnloadAllScenes();
world->LoadScene("/assets/maps/L_Desert.sass");
```

The default scene always exists while the game runs. Use `World::GetDefaultScene` for entities that are spawned at runtime.

The map loaded at startup is `defaultGameMap` in the project settings. Pass `-map <path>` on the command line to override it.

## Prefabs

A prefab is a saved entity, with its children and components:

```cpp
const auto prefab = asset::AssetManager::Get()->GetAsset<ecs::Prefab>("/assets/prefabs/bullet.sass");
auto spawned = world->InstantiatePrefab(world->GetDefaultScene(), prefab, &position);
const auto entity = spawned.GetEntity();
```

The optional position, rotation and scale apply to the root. Children keep their offsets from it.

To set up the components of the new entities, use `ForEachEntity`. It visits every entity in the prefab that has all of the given components:

```cpp
const std::function<void(const ecs::Id&, ecs::components::TransformComponent*)> setup =
    [](const ecs::Id&, ecs::components::TransformComponent* transform)
    {
        transform->rot.y = 90.f;
    };
spawned.ForEachEntity(setup);
```

To spawn something that a client should see without waiting for the server, use [`SpawnPredicted`](NetworkingOverview.md#spawning) instead.

## Signals

A signal is a component member that code can subscribe to. The engine uses them for events such as collisions and button presses:

```cpp
collider->onCollisionEnter.Subscribe(OnBulletHit);
```

Signals are queued when they are broadcast, and handled after systems have finished: at the end of the tick, or at the end of the frame for those raised outside of a tick. By then the entities involved may have been destroyed, so check `World::IsAlive` first.

**`onCollisionEnter` is raised on every collision pass while two colliders touch**, which can be more than once per tick. Handlers must cope with being called again for the same pair.

To let a signal that is set up in the editor call a system, mark the method with `SPARK_FUNCTION()`:

```cpp
SPARK_FUNCTION()
void OnHostPressed();
```

Functions subscribed from code are not saved. Subscribe again each time the entity is spawned.

## Observers

An observer is told when a component of one type is added or removed. Use one to set up or clean up something that the component refers to.

```cpp
class MeshObserver : public ecs::Observer<ecs::components::MeshComponent>
{
    void OnAdded(const ecs::Id& entity, ecs::components::MeshComponent* component) override;
    void OnRemoved(const ecs::Id& entity, ecs::components::MeshComponent* component) override;
};
```

Create it by overriding `CreateInitialObservers` in your application:

```cpp
void MyApplication::CreateInitialObservers()
{
    Application::CreateInitialObservers();
    m_World.CreateObserver<MeshObserver, ecs::components::MeshComponent>();
}
```

`OnRemoved` is also called when the entity is destroyed.

## Code Generation

The macros above are read by the header tool, which generates the reflection and registration code. It runs when CMake configures, so **run CMake again after adding, renaming or removing a component or system, or changing its members**.
