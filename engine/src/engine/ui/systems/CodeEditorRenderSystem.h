#pragma once

#include "spark.h"
#include "engine/ecs/System.h"

namespace se::ui::systems
{
    class CodeEditorRenderSystem : public ecs::EngineSystem
    {
        SPARK_SYSTEM()

    public:
        static ecs::SystemDeclaration GetSystemDeclaration();
        void OnRender(const ecs::QueryResults&) override;
    };
}
