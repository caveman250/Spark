#pragma once

#include "engine/asset/shader/graph/ShaderGraph.h"

namespace se::editor::ui::util
{
    enum class DeclarationField
    {
        Name,
        Type,
        Size,
        Flags
    };

    struct ShaderDeclaration
    {
        bool setting = false;
        std::string name = {};
        std::string type = {};
        std::string flags = {};
        std::string size = {};
        std::vector<std::string> types = {};

        bool operator==(const ShaderDeclaration&) const = default;
    };

    std::vector<ShaderDeclaration> GetShaderDeclarations(const asset::shader::graph::ShaderGraph& graph);
    std::vector<std::string> GetDeclarationOptions(const asset::shader::graph::ShaderGraph& graph,
                                                   const asset::shader::graph::ShaderGraphNode& node);
    void SetNodeDeclaration(asset::shader::graph::ShaderGraph& graph, int nodeId, const std::string& name);
    void UseFirstDeclaration(asset::shader::graph::ShaderGraph& graph, int nodeId);
    void AddShaderDeclaration(asset::shader::graph::ShaderGraph& graph, bool setting);
    void SetShaderDeclaration(asset::shader::graph::ShaderGraph& graph, bool setting, const std::string& name, DeclarationField field,
                              const std::string& value);
    void RemoveShaderDeclaration(asset::shader::graph::ShaderGraph& graph, bool setting, const std::string& name);
}
