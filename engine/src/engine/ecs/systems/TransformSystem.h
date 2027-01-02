#pragma once

#include "engine/ecs/System.h"
#include "engine/ecs/components/TransformComponent.h"

using namespace se;
using namespace se::ecs::components;

namespace se::ecs::systems
{
    class TransformSystem : public EngineSystem
    {
        SPARK_SYSTEM()
    public:
        static SystemDeclaration GetSystemDeclaration();
        void OnUpdate(const QueryResults& results) override;
        void OnFixedUpdate(const QueryResults& results) override;
        void OnSimulate(const QueryResults& results) override;
    };
}
