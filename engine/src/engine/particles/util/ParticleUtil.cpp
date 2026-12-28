#include "ParticleUtil.h"

#include "engine/Application.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/particles/components/ParticleSystemComponent.h"

namespace se::particles::util
{
    void Restart(components::ParticleSystemComponent& component)
    {
        component.emitters.clear();
        component.finished = false;
    }

    ecs::Id SpawnParticleSystem(const ecs::Id& scene,
                                const std::string& path,
                                const math::Vec3& pos,
                                const math::Vec3& forward)
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id entity = world->CreateEntity(scene, "Particle Effect");

        auto* transform = world->AddComponent<ecs::components::TransformComponent>(entity);
        transform->pos = pos;
        transform->rot.y = math::DirToYawDegrees(forward);

        auto* component = world->AddComponent<components::ParticleSystemComponent>(entity);
        component->system = path;
        component->destroyOnFinish = true;

        return entity;
    }
}
