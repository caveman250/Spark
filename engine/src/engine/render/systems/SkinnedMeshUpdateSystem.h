#pragma once

#include "engine/ecs/System.h"

namespace se::render::systems
{
    class SkinnedMeshUpdateSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()
    public:
        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnUpdate(const ecs::QueryResults&) override;
    };
}
