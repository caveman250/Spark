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

    struct ShaderParameter
    {
        std::string type = {};
        std::string name = {};
    };

    std::vector<ShaderParameter> GetParameters(const ShaderGraphNode& node);
    std::vector<std::string> GetInputPins(const ShaderGraphNode& node, bool hasStatements = false);
    std::vector<std::string> GetOutputPins(const ShaderGraphNode& node, bool hasStatements = false);
    std::vector<std::string> GetVisibleVariables(const ShaderGraph& graph, const ShaderGraphNode& node);
    std::vector<std::string> GetAssignableVariables(const ShaderGraph& graph, const ShaderGraphNode& node);
    bool CanSelectAssignTarget(const ShaderGraph& graph, const ShaderGraphNode& node);
    std::string GetAssignedVariable(const ShaderGraph& graph, const ShaderGraphNode& node);
    void SetAssignedVariable(ShaderGraph& graph, int node, const std::string& name);
    std::vector<std::string> GetSectionPins(const ShaderGraphNode& node);
    std::vector<std::string> GetSectionDataPins(const ShaderGraphNode& node);
    std::string GetSectionLabel(const std::string& pin);
    std::string GetNodeTitle(const ShaderGraphNode& node);
    std::vector<std::pair<std::string, std::string>> GetNodeFields(const ShaderGraphNode& node);
    void SetNodeField(ShaderGraphNode& node, int field, const std::string& text);
    bool HasStatements(const ShaderGraph& graph);
    std::string GetDefaultLocalValue(const std::string& type);
    std::string GetNodePort(const ShaderGraphNode& node, size_t index);
    std::string GetPortType(const ShaderGraph& graph, const ShaderGraphNode& node, const std::string& port);

    int AddShaderGraphNode(ShaderGraph& graph, ShaderGraphNodeKind kind, const std::string& name, const math::Vec2& position);
    ShaderGraphNode* FindShaderGraphNode(ShaderGraph& graph, int id);
    ShaderGraph CreateDefaultShaderGraph(ShaderType stage);
    ShaderGraph CollapseReroutes(const ShaderGraph& graph);
    void RemoveRerouteNode(ShaderGraph& graph, int id);

    std::string SerialiseShaderGraph(const ShaderGraph& graph);
    std::optional<ShaderGraph> ParseShaderGraph(const std::string& text);
}
