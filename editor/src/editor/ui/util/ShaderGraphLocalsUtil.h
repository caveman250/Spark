#pragma once

#include "engine/asset/shader/graph/ShaderGraph.h"

namespace se::editor::ui::util
{
    enum class LocalField
    {
        Type,
        Name,
        Value
    };

    struct LocalVariable
    {
        int id = 0;
        std::string type = {};
        std::string name = {};
        std::string value = {};

        bool operator==(const LocalVariable&) const = default;
    };

    struct LocalScope
    {
        int container = 0;
        std::string section = {};
        std::string title = {};
        std::vector<LocalVariable> variables = {};

        bool operator==(const LocalScope&) const = default;
    };

    std::vector<LocalScope> GetLocalScopes(const asset::shader::graph::ShaderGraph& graph, const std::string& function, int selected);
    void AddLocalVariable(asset::shader::graph::ShaderGraph& graph, const std::string& function, int container,
                          const std::string& section);
    void SetLocalVariable(asset::shader::graph::ShaderGraph& graph, int local, LocalField field, const std::string& text);
    void RemoveLocalVariable(asset::shader::graph::ShaderGraph& graph, int local);
    void PruneLocalVariables(asset::shader::graph::ShaderGraph& graph);
    std::string FormatShaderConstantValue(const asset::shader::graph::ShaderGraphNode& node);
    void SetShaderConstantValue(asset::shader::graph::ShaderGraphNode& node, const std::string& text);
}
