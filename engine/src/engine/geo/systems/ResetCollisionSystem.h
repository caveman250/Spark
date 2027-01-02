#pragma once

#include "spark.h"
#include "engine/ecs/System.h"

namespace se::geo::systems
{
    class ResetCollisionSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()

        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnFixedUpdate(const ecs::QueryResults&) override;
        void OnSimulate(const ecs::QueryResults&) override;
    };
}
