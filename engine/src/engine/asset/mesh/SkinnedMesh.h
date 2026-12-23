#pragma once

#include "spark.h"
#include "StaticMesh.h"

namespace se::asset
{
    struct SkinnedMesh : StaticMesh
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::vector<math::IntVec4> boneIndices;

        SPARK_MEMBER(Serialized)
        std::vector<math::Vec4> boneWeights;
    };
}
