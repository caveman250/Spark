#pragma once
#include "DetourNavMesh.h"
#include "engine/ecs/Component.h"

namespace se::navigation::singleton_components
{
    struct NavMeshComponent : ecs::Component
    {
        SPARK_SINGLETON_COMPONENT()

        dtNavMesh* navMesh = nullptr;
    };
}
