#pragma once

#include "engine/ecs/System.h"

using namespace se;

namespace se::editor::systems
{
    class MenuBarSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()

        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnUpdate(const ecs::QueryResults& results) override;
    };
}
