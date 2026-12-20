#pragma once
#include "engine/asset/mesh/StaticMesh.h"

namespace se::geo::util
{
    OBB CalculateMeshOBB(const std::vector<math::Vec3>& vertices);
    OBB GetMeshOBB(const OBB& storedOBB, const std::vector<math::Vec3>& vertices);

    asset::StaticMesh CreateRectMesh(const math::Vec2& topLeft, const math::Vec2& size);
    asset::StaticMesh CreateCircleMesh(float radius, size_t steps, size_t startIndex = 0, size_t endIndex = std::numeric_limits<size_t>::max());
    asset::StaticMesh CreateCircleMesh(float radius, float innerRadius, size_t steps, size_t startIndex = 0, size_t endIndex = std::numeric_limits<size_t>::max());;
}
