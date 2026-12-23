#pragma once 

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/ui/Rect.h"

namespace se::ui::components 
{
    struct ContextMenuComponent : ecs::Component
    {
        SPARK_COMPONENT()

        std::optional<Rect> ownerRect = {};

        std::shared_ptr<bool> isOpen = {};
    };
}