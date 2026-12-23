#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/render/MaterialInstance.h"

namespace se::ui::components
{
    struct HoverHighlightComponent : ecs::Component
    {
        SPARK_COMPONENT()

        std::shared_ptr<render::MaterialInstance> normal = {};
        std::shared_ptr<render::MaterialInstance> highlighted = {};
    };
}
