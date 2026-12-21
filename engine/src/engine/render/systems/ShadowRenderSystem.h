#pragma once

#include "engine/ecs/System.h"

namespace se::render::systems
{
    class ShadowRenderSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()
    public:
        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnRender(const ecs::QueryResults&) override;
    };
}