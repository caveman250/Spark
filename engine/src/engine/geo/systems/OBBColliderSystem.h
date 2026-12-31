#pragma once

#include "engine/ecs/System.h"

namespace se::geo::systems
{
    class OBBColliderSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()

        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnUpdate(const ecs::QueryResults&) override;
        void OnSimulate(const ecs::QueryResults&) override;
    };
}
