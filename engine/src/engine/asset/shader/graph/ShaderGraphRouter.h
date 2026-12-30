#pragma once

#include "ShaderGraph.h"

#if SPARK_EDITOR

namespace se::asset::shader::graph
{
    math::Vec2 EstimateShaderNodeSize(const ShaderGraphNode& node, bool statements);
    math::Vec2 GetShaderNodeSize(const ShaderGraph& graph, const ShaderGraphNode& node, bool statements);
    math::Vec2 GetShaderSectionSize(const ShaderGraph& graph, const ShaderGraphNode& container, const std::string& section,
                                    bool statements);
    math::Vec2 GetShaderSectionOrigin(const ShaderGraph& graph, const ShaderGraphNode& container, const std::string& section,
                                      bool statements);
    math::Vec2 GetShaderNodePosition(const ShaderGraph& graph, const ShaderGraphNode& node, bool statements);
    std::map<int, std::string> ValidateShaderGraphScopes(const ShaderGraph& graph);
    void RouteShaderGraphLinks(ShaderGraph& graph);
}

#endif
