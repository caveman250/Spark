#pragma once

#include "spark.h"
#include "engine/ecs/System.h"

namespace se::render::systems
{
    class RectLightSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()

        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnUpdate(const ecs::QueryResults&) override;
#if SPARK_EDITOR
        void OnRender(const ecs::QueryResults&) override;
#endif
    };
}
