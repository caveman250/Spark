#pragma once

#if SPARK_EDITOR

#include "ShaderGraph.h"

namespace se::asset::shader::graph
{
    std::optional<ShaderGraph> ImportShaderSource(const std::string& source, std::string& outError);
    void ArrangeLegacyShaderGraph(ShaderGraph& graph);
}

#endif
