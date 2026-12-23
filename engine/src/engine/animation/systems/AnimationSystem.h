#pragma once

#include "engine/ecs/System.h"

namespace se::animation::systems
{
    class AnimationSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()
    public:
        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnUpdate(const ecs::QueryResults&) override;
    };
}
