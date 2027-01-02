# Networking Overview

- [Networking Overview](#networking-overview)
  - [How It Works](#how-it-works)
  - [Starting a Session](#starting-a-session)
  - [Players Joining and Leaving](#players-joining-and-leaving)
  - [Replicating Entities](#replicating-entities)
    - [Changing an Entity After It Spawns](#changing-an-entity-after-it-spawns)
  - [Replicating Members](#replicating-members)
  - [Ownership](#ownership)
  - [Authority](#authority)
  - [Prediction](#prediction)
    - [Rules for OnSimulate](#rules-for-onsimulate)
    - [One-Off Actions](#one-off-actions)
  - [Spawning](#spawning)
  - [Effects](#effects)
  - [Physics](#physics)
  - [What Each Player Sees](#what-each-player-sees)
  - [Testing](#testing)
  - [Limitations](#limitations)
  - [Common Mistakes](#common-mistakes)

See also: [ECS Overview](ECSOverview.md), [Systems](Systems.md)

## How It Works

Spark multiplayer is server authoritative. One player hosts the game and is the server, and the others connect as clients.

- **The server runs the real game** and sends changes to the clients.
- **Clients send their inputs**, not their positions, so a client cannot simply move itself.
- **Clients predict their own entities**, so that the controls respond immediately. When the server disagrees, the client is corrected.
- **Everything else on a client is shown slightly in the past**, so that it moves smoothly between updates.

The same code runs on the server, on clients and in single player. Systems check whether they have [authority](#authority) before changing state.

Messages are sent and received once per [simulation tick](Systems.md#the-frame), not once per rendered frame.

Networking is only built in when `SPARK_NETWORKING` is set. Check it with `Application::HasNetworking()`.

## Starting a Session

From code:

```cpp
auto* app = Application::Get();
app->StartNetworkSession(net::NetworkRole::Server, "0.0.0.0", 27015);
app->StartNetworkSession(net::NetworkRole::Client, serverAddress, 27015);
```

For a server, the address is the network interface to listen on. `0.0.0.0` accepts players from other machines, while `127.0.0.1` only accepts those on the same one.

`StartNetworkSession` returns before a client has connected. The client keeps trying in the background, and gives up after a timeout. Use `NetworkUtil::IsConnected` to find out when it has joined, and `Application::StopNetworkSession` to leave.

The engine does not tell clients which map to load. **Load the same map on every machine** before starting the session.

From the command line, without the editor UI:

| Argument | Effect |
|---|---|
| `-host` | Start as the server |
| `-client` | Start as a client |
| `-address <ip>` | The address to listen on or connect to. Defaults to `127.0.0.1` |
| `-port <n>` | Defaults to `27015` |

The editor can also launch extra clients when you press play, if more than one player is selected.

## Players Joining and Leaving

Each machine is a peer with a `PeerId`. The server is always `ServerPeer` (0), and clients count up from 1. Ids are not reused during a session.

Override these in your application. They are only called on the server:

```cpp
void MyApplication::OnPeerConnected(const net::PeerId peer)
{
    auto* session = m_World.GetSingletonComponent<net::singleton_components::NetworkSessionComponent>();
    const auto prefab = asset::AssetManager::Get()->GetAsset<ecs::Prefab>("/assets/prefabs/player.sass");
    const auto entity = m_World.InstantiatePrefab(m_World.GetDefaultScene(), prefab).GetEntity();
    net::util::NetworkUtil::SetOwner(session, m_World, entity, peer);
}
```

- `OnPeerConnected` is not called for the host itself, so its player must be spawned separately.
- `OnPeerDisconnected` destroys everything that the peer owned. Call the base version if you override it and want to keep that.

When a client leaves or loses its connection, the entities it received from the server are destroyed, and it carries on offline.

## Replicating Entities

An entity is replicated when its `Replicated` flag is set. Tick **Replicated** in the editor's properties window, or set it from code:

```cpp
bits::SetFlag(*entity.flags, ecs::IdFlags::Replicated);
```

- **Flag the root.** Its children are replicated with it.
- **Spawn and destroy it on the server only.** Clients follow. The exception is [predicted spawning](#spawning).
- **Prefabs are sent by path.** Every machine must have the same version of the asset. Entities that are not made from a prefab are sent in full. Everything else works the same for both.
- **Replicated entities placed in a map are replaced.** A client destroys its own copies and uses the server's.

### Changing an Entity After It Spawns

Clients follow these changes when the server makes them to a replicated entity, or to anything below it in the hierarchy:

- Adding or removing a component
- Adding or destroying a child, with everything below it
- Moving a child to another parent within the same entity

No tags or flags are needed on the children, and players who join later get the current state.

- **Components arrive with the values of their `Serialized` and `Replicated` members.** After that, only `Replicated` members are kept up to date.
- **Changes that only a client makes are left alone**, such as attaching a local effect. They are not sent to anyone else. A local child is destroyed along with its parent.
- **A detached child disappears from clients**, unless it has its own `Replicated` flag. With the flag, it becomes a separate replicated entity.
- **The order of children is not replicated.** New children are added at the end.
- Removing a component and adding it back within one tick is not noticed as a change. Its `Replicated` members still update.

## Replicating Members

Tag members to choose who controls them:

```cpp
SPARK_MEMBER(Serialized, Replicated)
float health = 100.f;

SPARK_MEMBER(Replicated, OwnerAuthority)
bool isMovingUp = false;

SPARK_MEMBER(Replicated, Predicted)
float fuel = 100.f;
```

| Tags | Set by | Use for |
|---|---|---|
| `Replicated` | The server | Health, scores, AI state |
| `Replicated, OwnerAuthority` | The client that owns the entity | Inputs |
| `Replicated, Predicted` | The server, with the owner predicting it | State changed by `OnSimulate` |

Only members that changed are sent. On `TransformComponent`, `pos` and `rot` are `Predicted`, and `scale` is `Replicated`.

**The server does not check `OwnerAuthority` members.** Use them for what the player wants to do, never for the result: send "fire", not "I hit this tank".

Supported types are numbers, `bool`, enums, `std::string`, `string::Symbol`, and `std::vector` or reflected structs of these. Inside a struct, only members tagged `Serialized` or `Replicated` are sent. Other types, including `ecs::Id`, are not supported. An entity's id is different on each machine.

Singleton components can have `Replicated` members too. They have no owner, so the other two tags have no effect on them.

## Ownership

Every replicated entity is owned by one peer, which is the server by default. An entity's owner provides its inputs and predicts it.

| Method | Use |
|---|---|
| `NetworkUtil::SetOwner` | Give an entity to a peer. Server only, and the entity must be a replicated root |
| `NetworkUtil::IsLocallyOwned` | Whether this machine owns the entity, for example to choose which player the camera follows |
| `NetworkUtil::GetOwner` | The peer that owns the entity |
| `NetworkUtil::GetEntitiesOwnedBy` | Everything that a peer owns |

Input should only be applied to locally owned entities:

```cpp
if (net::util::NetworkUtil::IsLocallyOwned(session, entities[i]))
{
    players[i].isMovingUp = input::InputUtil::IsKeyDown(input, input::Key::W);
}
```

## Authority

Owning an entity does not mean that you can change it. Check authority before writing to state that is replicated:

| Method | True on | Use for |
|---|---|---|
| `HasAuthority(session)` | The server, and offline | Game rules: damage, scores, respawning, AI |
| `HasAuthority(session, updateData, entity)` in `OnFixedUpdate` | The same, and on a client for entities it spawned predictively | Moving entities, such as bullets |
| `HasAuthority(session, updateData, entity)` in `OnSimulate` | Only the entities that this pass simulates | Everything in `OnSimulate` |

If a client changes a replicated member without authority, nothing corrects it until the server next changes that member.

## Prediction

Without prediction, a player would press a key and wait for the server's reply before moving. Instead, the client applies its own input immediately:

1. Each tick, the client stores its input, simulates it, and sends it to the server.
2. The server simulates the same input, and replies with the result.
3. If the result matches, nothing happens. If not, the client goes back to the server's result and simulates every later input again.
4. The remaining difference is smoothed out on screen over a few frames. A large one snaps.

This happens in `OnSimulate`, for the `Predicted` members of entities that the client owns.

### Rules for OnSimulate

Step 3 only works if the client and server get the same result from the same input. In `OnSimulate`:

- **Always check `HasAuthority(session, updateData, entity)`.** The hook runs once for each input being simulated. Without the check, entities move once per pass.
- **Only read** `OwnerAuthority` members, `Predicted` members, and members that never change. Anything else may differ between the two, or between the first run and a replay.
- **Only write** `Predicted` members.
- **Use `updateData.GetDeltaTime()`.** It is the length of the tick being simulated.
- **Check `updateData.IsReplay()`** before doing anything that should happen once.

See [OnSimulate](Systems.md#onsimulate) for an example.

### One-Off Actions

For actions such as firing, a `bool` that is true for one frame can be missed, as a frame may have no tick. Use a counter:

```cpp
SPARK_MEMBER(Replicated, OwnerAuthority)
uint32_t shotsRequested = 0;

SPARK_MEMBER(Replicated, Predicted)
uint32_t shotsFired = 0;
```

Increment `shotsRequested` in `OnUpdate` when the button is pressed. In `OnSimulate`, fire when the two differ, then set `shotsFired` to match. Limit the rate of fire in `OnSimulate` as well, as the server cannot trust the client to do it.

## Spawning

Most entities are spawned by the server with `InstantiatePrefab`, and appear on clients a moment later.

For something that the player causes directly, such as a bullet, use `SpawnPredicted` from `OnSimulate`:

```cpp
auto bullet = net::util::SimulationUtil::SpawnPredicted(session, updateData, bulletPrefab, position);
if (!bullet)
{
    return;
}
```

The client spawns its copy immediately. When the server's arrives, the two are matched and the client keeps its own.

- It returns nothing during a replay, as the entity already exists.
- The prefab must have the `Replicated` flag, or the copies are not matched and the player sees two.
- The client and server must spawn the same things in the same order within a system.
- Move the entity from `OnFixedUpdate`, where the client has authority over its own copy.

## Effects

Use `SimulationUtil::SpawnEffect` for a particle effect that several machines may trigger for the same event, such as a bullet impact:

```cpp
net::util::SimulationUtil::SpawnEffect(session, bullet, "/assets/particles/impact.sass", position, normal);
```

`cause` is the entity that identifies the event. Each machine shows the effect once, whether it happened there first or the server reported it. Everyone must use the same cause, or the effect shows twice.

## Physics

Tick **Replicated** on every dynamic [rigid body](Systems.md#physics). Without it, the body only moves on the server.

- **The server simulates bodies, and clients interpolate them.**
- **A client predicts a body that its own entities push**, and anything that body then hits, until it comes to rest. Small differences from the server are ignored, as the two do not step a pushed body at exactly the same moments.
- **Call `physics::util::ApplyImpulse` on the server and on the client that caused it**, such as from the hit signal of a predicted bullet. The client predicts the result, and is corrected if the server disagrees.
- Every awake body is sent to every client each tick. Hundreds of moving bodies will use a lot of bandwidth.

## What Each Player Sees

| | On the server | On a client |
|---|---|---|
| Your own player | Immediate | Immediate, through prediction |
| Other players | As their inputs arrive, plus a small buffer | About 100 ms behind what was received |
| AI and other server entities | Immediate | About 100 ms behind what was received |

The server buffers 2 ticks of each client's input, and up to 6 on an unsteady connection. This hides variation in latency that would otherwise make clients move unevenly. After a stall, the server plays the client's inputs at twice the speed until it has caught up.

## Testing

Always test with simulated latency. Many mistakes cannot be seen without it.

| Argument | Effect |
|---|---|
| `-latency <ms>` | Delays outgoing data |
| `-jitter <ms>` | Adds a random extra delay |
| `-netstats` | Logs rollbacks and unacknowledged frames every 5 seconds |

The delay applies to the machine it is passed to. Pass it to both the server and the client to delay both directions.

In `-netstats` on a client:

- **Rollbacks** are corrections from the server. A few are normal, for example when players collide. A steady stream while moving alone means that [the rules for OnSimulate](#rules-for-onsimulate) are being broken.
- **Unacknowledged frames** are inputs that the server has not replied to yet. The number grows with latency, but should settle. If it keeps climbing, the server is falling behind.

## Limitations

- Messages use TCP. A lost packet delays everything behind it, so a poor connection shows up as short stalls.
- IPv4 only. There is no matchmaking or NAT traversal, so the host may need to forward its port.
- Connections are not encrypted or authenticated.
- All replicated entities are sent to all clients, including those a player should not be able to see.
- The host's game runs the server. If the host pauses, so does everyone, and if it leaves, the session ends.