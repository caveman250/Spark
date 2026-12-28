#pragma once

#include "engine/ecs/System.h"

namespace se::particles::systems
{
    class ParticleRenderSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()
    public:
        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnRender(const ecs::QueryResults&) override;
    };
}
