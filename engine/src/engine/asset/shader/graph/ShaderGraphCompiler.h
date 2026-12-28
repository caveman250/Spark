#pragma once

#if SPARK_EDITOR

#include "ShaderGraph.h"

namespace se::asset::shader::graph
{
    std::optional<std::string> GenerateShaderGraphSource(const ShaderGraph& graph, std::string& outError);
    std::optional<Shader> CompileShaderGraph(const ShaderGraph& graph, std::string& outError);
}

#endif
