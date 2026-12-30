#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"

namespace se::net::components
{
    struct NetworkComponent : ecs::Component
    {
        SPARK_COMPONENT()

        uint32_t netId = 0;
        uint32_t ownerPeer = 0;
    };
}
