#include "ParticleUpdateSystem.h"

#include "engine/Application.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/systems/RootTransformSystem.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/particles/components/ParticleSystemComponent.h"
#include "engine/particles/util/ParticleUtil.h"

using namespace se::ecs::components;

namespace se::particles::systems
{
    static constexpr float MaxTimeStep = 0.1f;
    ecs::SystemDeclaration ParticleUpdateSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("ParticleUpdateSystem")
                .WithComponent<const TransformComponent>()
                .WithComponent<components::ParticleSystemComponent>()
                .WithDependency<ecs::systems::RootTransformSystem>();
    }

    void ParticleUpdateSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ParticleUpdateSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            auto* world = Application::Get()->GetWorld();
            const auto& entities = updateData.GetEntities();
            const auto* transforms = updateData.GetComponentArray<const TransformComponent>();
            auto* particleComps = updateData.GetComponentArray<components::ParticleSystemComponent>();
            const float frameTime = std::min(Application::Get()->GetDeltaTime(), MaxTimeStep);
#if SPARK_EDITOR
            auto* editor = Application::Get()->GetEditor();
            const bool gameRunning = editor->InGameMode();
#else
            constexpr bool gameRunning = true;
#endif

            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& component = particleComps[i];
                const auto& transform = transforms[i];
                if (!component.system.IsSet() || transform.worldTransform[3].x == std::numeric_limits<float>::max())
                {
                    continue;
                }

                const auto& system = component.system.GetAsset();
                if (!system)
                {
                    continue;
                }

                bool paused = component.paused;
#if SPARK_EDITOR
                if (*entities[i].scene != editor->GetModeManager().GetAssetScene())
                {
                    paused |= gameRunning && world->Paused();
                }
#else
                paused |= world->Paused();
#endif
                if (paused)
                {
                    continue;
                }

                component.emitters.resize(system->m_Emitters.size());
                bool finished = true;
                for (size_t emitter = 0; emitter < system->m_Emitters.size(); ++emitter)
                {
                    if (system->m_Emitters[emitter].enabled)
                    {
                        finished &= util::SimulateEmitter(system->m_Emitters[emitter], component.emitters[emitter], transform.worldTransform, frameTime);
                    }
                    else
                    {
                        component.emitters[emitter] = {};
                    }
                }
                component.finished = finished;

                if (finished && component.destroyOnFinish && gameRunning)
                {
                    world->DestroyEntity(entities[i]);
                }
            }
        });
    }
}
