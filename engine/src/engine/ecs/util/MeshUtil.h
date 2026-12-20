#pragma once
#include "DetourNavMesh.h"

namespace se::asset
{
    struct StaticMesh;
}

namespace se::ecs::components
{
    struct MeshComponent;
}

namespace se::ecs::util
{
    void InitMeshComponentFromMesh(components::MeshComponent* meshComp, const asset::StaticMesh& mesh);
    void InitMeshComponentFromRecast(components::MeshComponent* meshComp, const dtNavMesh* mesh);
}
