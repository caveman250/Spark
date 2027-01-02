# Systems

- [Systems](#systems)
  - [Quick Reference](#quick-reference)
  - [Creating a System](#creating-a-system)
  - [The Frame](#the-frame)
  - [Hooks](#hooks)
    - [OnInit](#oninit)
    - [OnUpdate](#onupdate)
    - [OnFixedUpdate](#onfixedupdate)
    - [OnSimulate](#onsimulate)
    - [OnLateUpdate](#onlateupdate)
    - [OnRender](#onrender)
    - [OnShutdown](#onshutdown)
  - [Transforms](#transforms)
  - [Delta Time](#delta-time)
  - [Declaring Components](#declaring-components)
  - [Ordering and Threading](#ordering-and-threading)
  - [Querying Parents and Children](#querying-parents-and-children)
  - [Physics](#physics)
  - [Engine Systems](#engine-systems)
  - [Common Mistakes](#common-mistakes)

See also: [ECS Overview](ECSOverview.md), [Networking Overview](NetworkingOverview.md)

A system is a class that runs logic over every entity with a given set of components. Components hold the data, systems hold the behaviour.

The game simulates at a fixed tick rate, while rendering runs as fast as it can. The hook you put your code in decides which of the two it belongs to.

## Quick Reference

| If your code... | Use |
|---|---|
| Reads input, or updates UI and animation state | `OnUpdate` |
| Is gameplay: projectiles, health, timers, AI | `OnFixedUpdate` |
| Is player movement or firing that a client must predict | `OnSimulate` |
| Follows or adjusts what is on screen: cameras, name tags | `OnLateUpdate` |
| Submits render commands | `OnRender` |

## Creating a System

Game systems derive from `ecs::AppSystem`, use the `SPARK_SYSTEM()` macro, and provide a static `GetSystemDeclaration`. Override only the hooks you need.

This system spins every entity that has a `SpinnerComponent`.

`SpinnerComponent.h`

```cpp
#pragma once
#include "engine/ecs/Component.h"

namespace app
{
    struct SpinnerComponent : se::ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        float degreesPerSecond = 90.f;
    };
}
```

`SpinnerSystem.h`

```cpp
#pragma once
#include "engine/ecs/System.h"

namespace app
{
    using namespace se;
    class SpinnerSystem : public ecs::AppSystem
    {
        SPARK_SYSTEM()

        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnFixedUpdate(const ecs::QueryResults& results) override;
    };
}
```

`SpinnerSystem.cpp`

```cpp
#include "SpinnerSystem.h"

#include "components/SpinnerComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/net/singleton_components/NetworkSessionComponent.h"
#include "engine/net/util/NetworkUtil.h"

namespace app
{
    ecs::SystemDeclaration SpinnerSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration()
               .WithSingletonComponent<const net::singleton_components::NetworkSessionComponent>()
               .WithComponent<const SpinnerComponent>()
               .WithComponent<ecs::components::TransformComponent>();
    }

    void SpinnerSystem::OnFixedUpdate(const ecs::QueryResults& results)
    {
        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            const auto* session = updateData.GetSingletonComponent<const net::singleton_components::NetworkSessionComponent>();
            const auto& entities = updateData.GetEntities();
            const auto* spinners = updateData.GetComponentArray<const SpinnerComponent>();
            auto* transforms = updateData.GetComponentArray<ecs::components::TransformComponent>();
            const float dt = updateData.GetDeltaTime();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                if (net::util::NetworkUtil::HasAuthority(session, updateData, entities[i]))
                {
                    transforms[i].rot.y += spinners[i].degreesPerSecond * dt;
                }
            }
        });
    }
}
```

Systems are registered and created automatically by the header tool. It runs when CMake configures, so **run CMake again after adding, renaming or removing a system**.

`ForEachArcheType` calls your function once per group of entities that share the same component types. Each array holds one element per entity, in the same order as `GetEntities()`.

## The Frame

Each rendered frame runs in this order:

1. App `OnUpdate`
2. Zero or more simulation ticks. Each one runs:
   1. App `OnFixedUpdate`
   2. `OnSimulate`, app systems then engine systems. This may run several times.
   3. Engine `OnFixedUpdate` (transforms and collision). Physics runs in `OnSimulate`, so that it can be predicted.
   4. [Signals](ECSOverview.md#signals)
   5. Network send
3. Moving transforms are blended between the last two ticks
4. App `OnLateUpdate`
5. Engine `OnUpdate`, then engine `OnLateUpdate`
6. Signals
7. `OnRender`

The number of ticks depends on how much time has passed. With 60 ticks per second at 120 fps, about every other frame has no tick. At 30 fps, most frames have two. After a long stall the simulation catches up by at most 0.25 seconds and skips the rest.

The tick rate is `simulationTickRate` in the project settings, 60 by default. Pass `-tickrate <n>` on the command line to override it. It is limited to between 10 and 240.

While the game is paused, or the editor is not in game mode, app systems only run `OnRender`.

## Hooks

### OnInit

Runs once, when the system is created.

### OnUpdate

Runs once per rendered frame, before any ticks.

Use it for input. Input events only last for one frame, and a frame may have no tick, so **reading input events in `OnFixedUpdate` or `OnSimulate` will miss some of them**. Store the result in a component for the simulation to read:

```cpp
player.isMovingUp = input::InputUtil::IsKeyDown(input, input::Key::W);
```

For one-off actions such as firing, increment a counter rather than setting a flag. See [One-Off Actions](NetworkingOverview.md#one-off-actions).

Do not move entities here. See [Transforms](#transforms).

### OnFixedUpdate

Runs exactly once per tick. This is the default choice for gameplay.

It also runs on clients, which must not change state that the server owns. Check `NetworkUtil::HasAuthority` before you write. [Authority](NetworkingOverview.md#authority) explains which version to use.

It is never replayed, so it is safe to spawn entities and play effects from here.

### OnSimulate

Runs the parts of the simulation that a client predicts: movement and firing of the entities it owns. Without prediction, players would feel their latency on every key press.

It can run several times in one tick:

- **On the server**, once for the server itself, and once for each input received from a client.
- **On a client**, once for the new tick. When the server corrects the client, it also runs again for every past tick since that correction.

Because of this, always check `HasAuthority(session, updateData, entity)`, which is only true for the entities being simulated in this pass. There are also limits on what you can read and write. Read [Rules for OnSimulate](NetworkingOverview.md#rules-for-onsimulate) before using this hook.

```cpp
void PlayerMovementSystem::OnSimulate(const ecs::QueryResults& results)
{
    ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
    {
        const auto* session = updateData.GetSingletonComponent<const net::singleton_components::NetworkSessionComponent>();
        const auto& entities = updateData.GetEntities();
        const auto* players = updateData.GetComponentArray<const PlayerComponent>();
        auto* transforms = updateData.GetComponentArray<ecs::components::TransformComponent>();

        for (size_t i = 0; i < entities.size(); ++i)
        {
            if (!net::util::NetworkUtil::HasAuthority(session, updateData, entities[i]))
            {
                continue;
            }

            if (players[i].isMovingUp)
            {
                transforms[i].pos.x -= players[i].moveSpeed * updateData.GetDeltaTime();
            }
        }
    });
}
```

To spawn something from here, such as a bullet, see [Spawning](NetworkingOverview.md#spawning).

If nothing needs to be predicted, use `OnFixedUpdate` instead.

### OnLateUpdate

Runs once per rendered frame, after transforms have been blended and before they are drawn. It is the only app hook that sees entities where they will appear this frame.

Use it for anything that follows something else. A camera that follows its target from `OnUpdate` is always one frame behind, which shows up as jitter.

It is also the place to override a blended value. For example, a turret that should follow the mouse at the full frame rate can set its rotation here, on top of the rotation that the simulation sets each tick.

Do not put gameplay here. It runs at the frame rate and sees blended positions.

### OnRender

Runs once per rendered frame, after all updates, to submit render commands. Most games do not need it. It may run on several threads at once, and should not change game state.

### OnShutdown

Runs when the system is destroyed.

## Transforms

`TransformComponent::pos` and `rot` hold different values at different points in the frame:

| Hook | `pos` and `rot` |
|---|---|
| `OnFixedUpdate`, `OnSimulate` | The true, simulated values |
| `OnLateUpdate`, `OnRender` | Blended between the last two ticks, for drawing |
| `OnUpdate` | The blended values from the previous frame |

The engine restores the true values before the next tick, so blending never affects the simulation.

- **Move entities in `OnFixedUpdate` or `OnSimulate`.**
- **Changes made anywhere else are treated as a teleport** and become the entity's new true position. Avoid `pos += ...` outside of a tick, as it starts from a blended value.
- **A visual change in `OnLateUpdate` must be made every frame** if the simulation also moves the entity, as blending overwrites it.
- **`worldTransform` is calculated from `pos`, `rot` and `scale` by the engine.** It does not change until the transform systems next run, so right after you move an entity it is out of date.

## Delta Time

Use `updateData.GetDeltaTime()`:

| Hook | Value |
|---|---|
| `OnUpdate`, `OnLateUpdate` | Time since the last rendered frame |
| `OnFixedUpdate` | The length of a tick |
| `OnSimulate` | The length of the tick being simulated, which for a client's input is the client's |
| `OnInit`, `OnRender`, `OnShutdown` | Always 0 |

`Application::Get()->GetDeltaTime()` gives the same values in `OnUpdate`, `OnLateUpdate` and `OnFixedUpdate`, but do not use it in `OnSimulate`.

Multiply by delta time in `OnFixedUpdate` too. The tick length is fixed while the game runs, but the tick rate can be changed in the project settings.

## Declaring Components

A system can only access what it declares. Anything else fails a verify and returns null.

| Method | Gives access to |
|---|---|
| `WithComponent<T>()` | A component that the entity must have |
| `WithSingletonComponent<T>()` | A component that exists once in the world |
| `WithVariantComponent<A, B>(mutability)` | One of several components. Only one variant is supported per system |
| `WithHeirachyQuery<T>()` | A component on a parent or child entity |
| `WithDependency<T>()` | Nothing. Makes this system run after `T` |

Declare a component as `const` if you only read it, and use the same constness when you fetch it. `WithComponent<const T>()` goes with `GetComponentArray<const T>()`. This also lets more systems run at the same time.

A system with only singleton components has no entities to loop over. Use `results.updateData` directly:

```cpp
auto* respawn = results.updateData.GetSingletonComponent<RespawnComponent>();
```

## Ordering and Threading

Systems in the same hook run in parallel when they do not conflict. Two systems conflict if they use the same component and at least one of them can change it. Conflicting systems never run at the same time, but their order is not defined unless you declare it:

```cpp
.WithDependency<EnemyWorldStateSystem>()
```

- **Dependencies only apply within a hook.** An `OnUpdate` system cannot depend on an `OnFixedUpdate` system. [The Frame](#the-frame) already decides that order.
- **Variant components and hierarchy queries are not checked for conflicts.** Add a dependency if another system uses the same components.
- **`World::GetComponent<T>` cannot be used from a system.** It fails while systems run, so declare what you need.

Entities and components that you create or destroy are queued, and applied between groups of systems. See [Creating and Destroying](ECSOverview.md#creating-and-destroying).

To split the work inside one system, pass `UpdateMode::MultiThreaded` to `ForEachArcheType` to process archetypes in parallel, or use `ecs::util::ParallelForEachEntity` to split up the entities of one archetype. Each entity must then only touch its own data.

## Querying Parents and Children

Declare the component with `WithHeirachyQuery`, then run a query for an entity:

```cpp
const auto query = ecs::HeirachyQueryDeclaration()
    .WithComponent<ecs::components::AnimatorComponent>();

RunChildQuery(entities[i], query, [](const ecs::SystemUpdateData& childData)
{
    auto* animator = childData.GetComponentArray<ecs::components::AnimatorComponent>();
    animator->layers.clear();
    return false;
});
```

| Method | Visits |
|---|---|
| `RunChildQuery` | Direct children |
| `RunRecursiveChildQuery` | All descendants |
| `RunQueryOnParent` | The parent, which must have the component |

Return `true` from a child query to stop early.

**The data passed to these queries has no delta time**, and `IsReplay()` is always false. Read both from the outer `updateData` and capture them.

## Physics

Add a `RigidBodyComponent` to a root entity that has an `OBBColliderComponent` or a `SphereColliderComponent`, and tick **dynamic** on the collider.

| Type | Behaviour |
|---|---|
| `Dynamic` | Moved by the physics system: gravity, contacts, friction and bouncing |
| `Kinematic` | Moved by your code. Pushes dynamic bodies at the speed it moves, and is blocked when they have nowhere to go |
| No rigid body | The collider is separated from others, but does not push dynamic bodies |

- **Do not set `pos` on a dynamic body.** Use `physics::util::ApplyImpulse` from a signal, which clients can [predict](NetworkingOverview.md#physics), or change `linearVelocity` from a system that has authority.
- `angularVelocity` is in radians per second, unlike `TransformComponent::rot`.
- Gravity is in the project settings. `gravityScale` changes it for one body.
- A body that stays still for half a second sleeps, until something moves into it. Sleeping bodies cost no bandwidth.
- `onCollisionEnter` fires once, when two colliders start touching.

Current limits:

- Rigid bodies on child entities are ignored, and each entity can have one collider.
- There is no continuous collision, so a small body that moves further than its own size in a tick can pass through things.
- A kinematic body pushes any mass equally well.

See [Physics](NetworkingOverview.md#physics) for how bodies are replicated.

## Engine Systems

Systems inside the engine derive from `ecs::EngineSystem`. They have the same hooks, with these differences:

- They run after the app systems in each stage, apart from `OnRender`, where they run first.
- `OnUpdate` and `OnLateUpdate` also run while paused and in edit mode.
- `OnFixedUpdate` runs once per rendered frame in edit mode, and does not run while paused.

## Common Mistakes

| Symptom | Likely cause |
|---|---|
| A new system never runs | CMake was not run again after adding it |
| Key presses or clicks are sometimes ignored | Input events are read in `OnFixedUpdate` or `OnSimulate` |
| Movement speed changes with the frame rate | Gameplay is in `OnUpdate` or `OnLateUpdate`, or delta time is not used |
| The camera jitters | It follows its target in `OnUpdate` instead of `OnLateUpdate` |
| A visual change to a transform flickers | It is made in `OnUpdate`, and blending overwrites it |
| A timer in a child query never advances | Delta time was read from the child query's data |

For problems that only happen in multiplayer, see [Networking Overview](NetworkingOverview.md#common-mistakes).
