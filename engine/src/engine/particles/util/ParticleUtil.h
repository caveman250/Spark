#pragma once

#include "spark.h"
#include "engine/math/math.h"

namespace se::particles::components
{
    struct ParticleSystemComponent;
}

namespace se::particles::util
{
    void Restart(components::ParticleSystemComponent& component);

    ecs::Id SpawnParticleSystem(const ecs::Id& scene,
                                const std::string& path,
                                const math::Vec3& pos,
                                const math::Vec3& forward = math::Vec3(0.f, 0.f, 1.f));
}
