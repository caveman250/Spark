#pragma once

#include <Recast.h>
#include <DetourNavMesh.h>
#include <vector>
#include <iostream>
#include "engine/geo/OBB.h"

namespace se::navigation::util
{
    dtNavMesh* BuildNavMeshFromOBBs(const std::vector<se::geo::OBB>& boxes);
    std::deque<se::math::Vec3> FindPath(dtNavMesh* navMesh,
                                        const se::math::Vec3& startPos,
                                        const se::math::Vec3& endPos,
                                        float distanceThreshold,
                                        bool requireLineOfSight);
}
