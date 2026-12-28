#pragma once

#include "ShaderGraph.h"
#include "engine/asset/shader/ast/Types.h"

namespace se::asset::shader::graph
{
    struct ShaderPortDef
    {
        std::string name = {};
        ast::AstType type = ast::AstType::Float;
    };

    enum class FunctionRule
    {
        SameVector,
        AllFloat,
        Vector,
        ScalarOrVec2,
        Length,
        Dot,
        Lerp
    };

    struct ShaderFunctionDef
    {
        std::string name = {};
        std::vector<std::string> inputs = {};
        FunctionRule rule = FunctionRule::SameVector;
    };

    const std::vector<ShaderPortDef>& GetInputPortDefs(ShaderType stage);
    const std::vector<ShaderPortDef>& GetOutputPortDefs(ShaderType stage);
    const std::vector<ShaderFunctionDef>& GetFunctionDefs();
    const ShaderFunctionDef* FindFunctionDef(const std::string& name);

    std::vector<std::string> GetInputPins(const ShaderGraphNode& node);
    std::vector<std::string> GetOutputPins(const ShaderGraphNode& node);
    std::string GetNodeTitle(const ShaderGraphNode& node);

    int AddShaderGraphNode(ShaderGraph& graph, ShaderGraphNodeKind kind, const std::string& name, const math::Vec2& position);
    ShaderGraphNode* FindShaderGraphNode(ShaderGraph& graph, int id);
    ShaderGraph CreateDefaultShaderGraph(ShaderType stage);

    std::string SerialiseShaderGraph(const ShaderGraph& graph);
    std::optional<ShaderGraph> ParseShaderGraph(const std::string& text);
}
