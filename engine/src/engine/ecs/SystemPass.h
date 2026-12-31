#pragma once

#include <cstdint>

namespace se::ecs
{
    struct SystemPass
    {
        float deltaTime = 0.f;
        uint32_t frame = 0;
        uint32_t owner = 0;
        uint32_t system = 0;
        bool isSimulating = false;
        bool isReplay = false;
    };
}
