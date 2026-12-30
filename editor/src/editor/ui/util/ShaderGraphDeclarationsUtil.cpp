#include "ShaderGraphDeclarationsUtil.h"

#include "engine/asset/shader/graph/ShaderGraphNodes.h"

namespace se::editor::ui::util
{
    namespace graph = asset::shader::graph;
    using Kind = graph::ShaderGraphNodeKind;

    static const std::vector<std::string> ValueTypes = { "float", "int", "bool", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4",
                                                         "mat3", "mat4" };
    static const std::vector<std::string> DepthTypes = { "sampler2DDepth", "samplerCubeDepth" };

    static bool Declares(const graph::ShaderGraphNode& node, const bool setting)
    {
        return setting ? node.kind == Kind::Setting
                       : node.kind == Kind::Uniform || node.kind == Kind::TextureSample || node.kind == Kind::TextureCompare;
    }

    static bool IsIdentifier(const std::string& text)
    {
        return !text.empty() && !std::isdigit(static_cast<unsigned char>(text.front())) &&
            std::ranges::all_of(text, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
    }

    static bool Contains(const std::vector<ShaderDeclaration>& declarations, const bool setting, const std::string& name)
    {
        return std::ranges::any_of(declarations, [&](const auto& other) { return other.setting == setting && other.name == name; });
    }

    static bool IsNameTaken(const graph::ShaderGraph& shaderGraph, const std::string& name)
    {
        const auto declarations = GetShaderDeclarations(shaderGraph);
        return Contains(declarations, false, name) || Contains(declarations, true, name) ||
            std::ranges::any_of(shaderGraph.constants, [&name](const auto& constant) { return constant.name == name; });
    }

    static auto& Stored(auto& shaderGraph, const bool setting)
    {
        return setting ? shaderGraph.settings : shaderGraph.uniforms;
    }

    std::vector<ShaderDeclaration> GetShaderDeclarations(const graph::ShaderGraph& shaderGraph)
    {
        std::vector<ShaderDeclaration> ret = {};
        for (const bool setting : { false, true })
        {
            for (const auto& node : shaderGraph.nodes)
            {
                if (!Declares(node, setting) || Contains(ret, setting, node.name))
                {
                    continue;
                }
                ShaderDeclaration declaration = { setting, node.name, graph::GetNodePort(node, 0), graph::GetNodePort(node, 1), {}, {} };
                if (node.kind == Kind::TextureSample && declaration.type.empty())
                {
                    declaration.type = "sampler2D";
                }
                for (const auto& other : shaderGraph.nodes)
                {
                    if (!setting && Declares(other, false) && other.name == node.name && !graph::GetNodePort(other, 2).empty())
                    {
                        declaration.size = graph::GetNodePort(other, 2);
                    }
                }
                ret.push_back(std::move(declaration));
            }
        }

        for (const bool setting : { false, true })
        {
            for (const auto& stored : Stored(shaderGraph, setting))
            {
                if (!Contains(ret, setting, stored.name))
                {
                    ret.push_back({ setting, stored.name, stored.type, stored.flags, stored.size, {} });
                }
            }
        }

        const auto count = ret.size();
        for (size_t i = 0; i < count; ++i)
        {
            const auto size = ret[i].size;
            const bool constant = std::ranges::any_of(shaderGraph.constants, [&size](const auto& other) { return other.name == size; });
            if (IsIdentifier(size) && !constant && !Contains(ret, true, size))
            {
                ret.push_back({ true, size, "int", "internal", {}, {} });
            }
        }

        for (auto& declaration : ret)
        {
            const auto sampled = [&](const Kind kind)
            {
                return !declaration.setting && std::ranges::any_of(shaderGraph.nodes, [&](const auto& node)
                {
                    return node.kind == kind && node.name == declaration.name;
                });
            };
            if (sampled(Kind::TextureCompare))
            {
                declaration.types = DepthTypes;
            }
            else if (sampled(Kind::TextureSample))
            {
                declaration.types = { declaration.type };
            }
            else
            {
                declaration.types = ValueTypes;
                if (!declaration.setting)
                {
                    declaration.types.emplace_back("sampler2D");
                    declaration.types.insert(declaration.types.end(), DepthTypes.begin(), DepthTypes.end());
                }
            }
        }
        return ret;
    }

    static void StoreDeclaration(graph::ShaderGraph& shaderGraph, const ShaderDeclaration& declaration)
    {
        auto& list = Stored(shaderGraph, declaration.setting);
        auto stored = std::ranges::find(list, declaration.name, &graph::ShaderGraphDeclaration::name);
        if (stored == list.end())
        {
            list.emplace_back();
            stored = std::prev(list.end());
        }
        stored->name = declaration.name;
        stored->type = declaration.type;
        stored->flags = declaration.flags;
        stored->size = declaration.size;
    }

    static bool Accepts(const Kind kind, const ShaderDeclaration& declaration)
    {
        const bool sampler = declaration.type.starts_with("sampler");
        const bool depth = std::ranges::contains(DepthTypes, declaration.type);
        switch (kind)
        {
            case Kind::Setting: return declaration.setting;
            case Kind::Uniform: return !declaration.setting && !sampler;
            case Kind::TextureSample: return !declaration.setting && sampler && !depth;
            case Kind::TextureCompare: return !declaration.setting && depth;
            default: return false;
        }
    }

    std::vector<std::string> GetDeclarationOptions(const graph::ShaderGraph& shaderGraph, const graph::ShaderGraphNode& node)
    {
        std::vector<std::string> ret = {};
        for (const auto& declaration : GetShaderDeclarations(shaderGraph))
        {
            if (Accepts(node.kind, declaration))
            {
                ret.push_back(declaration.name);
            }
        }
        if (!std::ranges::contains(ret, node.name))
        {
            ret.push_back(node.name);
        }
        return ret;
    }

    void SetNodeDeclaration(graph::ShaderGraph& shaderGraph, const int nodeId, const std::string& name)
    {
        auto* node = graph::FindShaderGraphNode(shaderGraph, nodeId);
        if (!node || node->name == name)
        {
            return;
        }
        const auto declarations = GetShaderDeclarations(shaderGraph);
        const bool setting = node->kind == Kind::Setting;
        const auto find = [&](const std::string& wanted)
        {
            return std::ranges::find_if(declarations, [&](const auto& other) { return other.setting == setting && other.name == wanted; });
        };
        const auto target = find(name);
        if (target == declarations.end() || !Accepts(node->kind, *target))
        {
            return;
        }
        if (const auto previous = find(node->name); previous != declarations.end())
        {
            StoreDeclaration(shaderGraph, *previous);
        }

        node->name = name;
        node->ports = { target->type, target->flags };
        if (setting)
        {
            return;
        }
        node->ports.push_back(target->size);
        if (target->size.empty())
        {
            std::erase_if(shaderGraph.links, [nodeId](const auto& link) { return link.toNode == nodeId && link.toPin == "index"; });
        }
    }

    void UseFirstDeclaration(graph::ShaderGraph& shaderGraph, const int nodeId)
    {
        auto* node = graph::FindShaderGraphNode(shaderGraph, nodeId);
        if (!node)
        {
            return;
        }
        const std::string placeholder = std::exchange(node->name, {});
        for (const auto& declaration : GetShaderDeclarations(shaderGraph))
        {
            if (declaration.name.empty() || !Accepts(node->kind, declaration))
            {
                continue;
            }
            node->name = declaration.name;
            node->ports = { declaration.type, declaration.flags };
            if (node->kind != Kind::Setting)
            {
                node->ports.push_back(declaration.size);
            }
            return;
        }
        node->name = placeholder;
    }

    void AddShaderDeclaration(graph::ShaderGraph& shaderGraph, const bool setting)
    {
        const std::string base = setting ? "setting" : "parameter";
        std::string name = base;
        for (int i = 1; IsNameTaken(shaderGraph, name); ++i)
        {
            name = std::format("{}_{}", base, i);
        }
        StoreDeclaration(shaderGraph, { setting, name, "float", {}, {}, {} });
    }

    void SetShaderDeclaration(graph::ShaderGraph& shaderGraph, const bool setting, const std::string& name, const DeclarationField field,
                              const std::string& value)
    {
        if (field == DeclarationField::Name && (value == name || !IsIdentifier(value) || IsNameTaken(shaderGraph, value)))
        {
            return;
        }
        if (field == DeclarationField::Size && value.empty())
        {
            return;
        }
        const auto declarations = GetShaderDeclarations(shaderGraph);
        const auto current = std::ranges::find_if(declarations, [&](const auto& other)
        {
            return other.setting == setting && other.name == name;
        });
        if (current == declarations.end())
        {
            return;
        }
        if (std::ranges::none_of(shaderGraph.nodes, [&](const auto& node) { return Declares(node, setting) && node.name == name; }))
        {
            StoreDeclaration(shaderGraph, *current);
        }
        if (field == DeclarationField::Name && setting)
        {
            for (auto& uniform : shaderGraph.uniforms)
            {
                if (uniform.size == name)
                {
                    uniform.size = value;
                }
            }
        }
        for (auto& stored : Stored(shaderGraph, setting))
        {
            if (stored.name == name)
            {
                (field == DeclarationField::Name ? stored.name
                    : field == DeclarationField::Type ? stored.type
                    : field == DeclarationField::Flags ? stored.flags : stored.size) = value;
            }
        }

        for (auto& node : shaderGraph.nodes)
        {
            if (field == DeclarationField::Name && setting && Declares(node, false) && graph::GetNodePort(node, 2) == name)
            {
                node.ports[2] = value;
            }
            if (!Declares(node, setting) || node.name != name)
            {
                continue;
            }
            if (field == DeclarationField::Name)
            {
                node.name = value;
                continue;
            }
            if (field == DeclarationField::Size && graph::GetNodePort(node, 2).empty())
            {
                continue;
            }
            const size_t port = field == DeclarationField::Type ? 0 : field == DeclarationField::Flags ? 1 : 2;
            node.ports.resize(std::max(node.ports.size(), port + 1));
            node.ports[port] = value;
        }
    }

    void RemoveShaderDeclaration(graph::ShaderGraph& shaderGraph, const bool setting, const std::string& name)
    {
        std::set<int> removed = {};
        for (const auto& node : shaderGraph.nodes)
        {
            if (Declares(node, setting) && node.name == name)
            {
                removed.insert(node.id);
            }
        }
        std::erase_if(Stored(shaderGraph, setting), [&name](const auto& stored) { return stored.name == name; });
        std::erase_if(shaderGraph.nodes, [&removed](const auto& node) { return removed.contains(node.id); });
        std::erase_if(shaderGraph.links, [&removed](const auto& link)
        {
            return removed.contains(link.fromNode) || removed.contains(link.toNode);
        });
    }
}
