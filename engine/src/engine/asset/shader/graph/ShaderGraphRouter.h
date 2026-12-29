#pragma once

#include "ShaderGraph.h"

#if SPARK_EDITOR

namespace se::asset::shader::graph
{
    math::Vec2 EstimateShaderNodeSize(const ShaderGraphNode& node, bool statements);
    void RouteShaderGraphLinks(ShaderGraph& graph);
}

#endif
