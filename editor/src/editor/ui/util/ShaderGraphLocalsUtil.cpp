#include "ShaderGraphLocalsUtil.h"

#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/asset/shader/graph/ShaderGraphRouter.h"

#include <sstream>

namespace se::editor::ui::util
{
    namespace graph = asset::shader::graph;
    using Kind = graph::ShaderGraphNodeKind;

    static const graph::ShaderGraphNode* Find(const graph::ShaderGraph& shaderGraph, const int id)
    {
        const auto it = std::ranges::find(shaderGraph.nodes, id, &graph::ShaderGraphNode::id);
        return it == shaderGraph.nodes.end() ? nullptr : &*it;
    }

    static LocalScope ReadScope(const graph::ShaderGraph& shaderGraph, const std::string& function, const int container,
                                const std::string& section)
    {
        LocalScope scope = { container, section, function.empty() ? "main" : function, {} };
        if (const auto* owner = container != 0 ? Find(shaderGraph, container) : nullptr)
        {
            if (owner->kind == Kind::For)
            {
                scope.title = "For";
            }
            else if (owner->kind == Kind::If)
            {
                scope.title = section == "false" ? "Else" : "If";
            }
            else
            {
                scope.title = "Scope";
            }
        }
        for (const auto& local : shaderGraph.locals)
        {
            if (local.function == function && local.parent == container && (container == 0 || local.section == section))
            {
                scope.variables.push_back({ local.id, local.type, local.name, local.value });
            }
        }
        return scope;
    }

    std::vector<LocalScope> GetLocalScopes(const graph::ShaderGraph& shaderGraph, const std::string& function, const int selected)
    {
        std::vector<std::pair<int, std::string>> path = {};
        const auto* node = Find(shaderGraph, selected);
        if (node && node->function == function && !graph::GetSectionPins(*node).empty())
        {
            const auto* current = node;
            for (size_t i = 0; current && current->parent != 0 && i < shaderGraph.nodes.size(); ++i)
            {
                path.emplace_back(current->parent, current->section);
                current = Find(shaderGraph, current->parent);
            }
            std::ranges::reverse(path);
            for (const auto& section : graph::GetSectionPins(*node))
            {
                path.emplace_back(node->id, section);
            }
        }

        std::vector<LocalScope> ret = { ReadScope(shaderGraph, function, 0, {}) };
        for (const auto& [container, section] : path)
        {
            ret.push_back(ReadScope(shaderGraph, function, container, section));
        }
        return ret;
    }

    static int ConstantSize(const std::string& type)
    {
        return type == "vec2" ? 2 : type == "vec3" ? 3 : type == "vec4" ? 4 : 1;
    }

    std::string FormatShaderConstantValue(const graph::ShaderGraphNode& node)
    {
        const float values[] = { node.value.x, node.value.y, node.value.z, node.value.w };
        std::string ret = std::format("{}", values[0]);
        for (int i = 1; i < ConstantSize(node.name); ++i)
        {
            ret += std::format(", {}", values[i]);
        }
        return ret;
    }

    void SetShaderConstantValue(graph::ShaderGraphNode& node, const std::string& text)
    {
        if (node.name == "bool" && (text == "true" || text == "false"))
        {
            node.value.x = text == "true" ? 1.f : 0.f;
            return;
        }
        std::string spaced = text;
        std::ranges::replace(spaced, ',', ' ');
        std::istringstream stream(spaced);
        float values[] = { node.value.x, node.value.y, node.value.z, node.value.w };
        float value = 0.f;
        for (int i = 0; i < 4 && stream >> value; ++i)
        {
            values[i] = value;
        }
        node.value = { values[0], values[1], values[2], values[3] };
    }

    static bool IsNameTaken(const graph::ShaderGraph& shaderGraph, const std::string& function, const std::string& name)
    {
        const auto matches = [&name](const auto& other) { return other.name == name; };
        if (std::ranges::any_of(shaderGraph.constants, matches) ||
            std::ranges::any_of(shaderGraph.locals, [&](const auto& local) { return local.function == function && local.name == name; }))
        {
            return true;
        }
        return std::ranges::any_of(shaderGraph.nodes, [&](const graph::ShaderGraphNode& node)
        {
            return node.function == function && node.kind == Kind::FunctionEntry &&
                std::ranges::any_of(graph::GetParameters(node), matches);
        });
    }

    void AddLocalVariable(graph::ShaderGraph& shaderGraph, const std::string& function, const int container,
                          const std::string& section)
    {
        graph::ShaderGraphLocal local = {};
        for (const auto& other : shaderGraph.locals)
        {
            local.id = std::max(local.id, other.id);
        }
        local.id++;
        local.type = "float";
        local.name = "local";
        for (int i = 1; IsNameTaken(shaderGraph, function, local.name); ++i)
        {
            local.name = std::format("local_{}", i);
        }
        local.value = graph::GetDefaultLocalValue(local.type);
        local.function = function;
        local.parent = container;
        local.section = container != 0 ? section : std::string{};
        shaderGraph.locals.push_back(std::move(local));
    }

    static void RenameReferences(graph::ShaderGraph& shaderGraph, const graph::ShaderGraphLocal& local, const std::string& name)
    {
        const auto shadowed = [&shaderGraph, &local](const int parent, const std::string& section)
        {
            return std::ranges::any_of(shaderGraph.locals, [&](const auto& other)
            {
                return other.id != local.id && other.function == local.function && other.name == local.name &&
                    other.parent == parent && (parent == 0 || other.section == section);
            });
        };
        const auto inScope = [&](const graph::ShaderGraphNode& node)
        {
            int parent = node.parent;
            std::string section = node.section;
            for (size_t i = 0; i <= shaderGraph.nodes.size(); ++i)
            {
                if (local.parent == 0 ? parent == 0 : parent == local.parent && section == local.section)
                {
                    return true;
                }
                const auto* owner = parent != 0 ? Find(shaderGraph, parent) : nullptr;
                if (!owner || shadowed(parent, section))
                {
                    return false;
                }
                parent = owner->parent;
                section = owner->section;
            }
            return false;
        };

        std::vector<int> references = {};
        for (const auto& node : shaderGraph.nodes)
        {
            const bool named = (node.kind == Kind::Variable && node.name == local.name) ||
                (node.kind == Kind::Assign && !node.ports.empty() && node.ports[0] == local.name);
            if (named && node.function == local.function && inScope(node))
            {
                references.push_back(node.id);
            }
        }
        for (const int id : references)
        {
            auto* node = graph::FindShaderGraphNode(shaderGraph, id);
            (node->kind == Kind::Assign ? node->ports[0] : node->name) = name;
        }
    }

    void SetLocalVariable(graph::ShaderGraph& shaderGraph, const int local, const LocalField field, const std::string& text)
    {
        const auto target = std::ranges::find(shaderGraph.locals, local, &graph::ShaderGraphLocal::id);
        if (target == shaderGraph.locals.end())
        {
            return;
        }

        if (field == LocalField::Name)
        {
            const bool identifier = !text.empty() && !std::isdigit(static_cast<unsigned char>(text.front())) &&
                std::ranges::all_of(text, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
            if (identifier && text != target->name && !IsNameTaken(shaderGraph, target->function, text))
            {
                RenameReferences(shaderGraph, *target, text);
                target->name = text;
            }
        }
        else if (field == LocalField::Type)
        {
            if (target->type != text)
            {
                target->type = text;
                target->value = graph::GetDefaultLocalValue(text);
            }
        }
        else
        {
            target->value = text.find_first_not_of(' ') == std::string::npos ? graph::GetDefaultLocalValue(target->type) : text;
        }
    }

    void RemoveLocalVariable(graph::ShaderGraph& shaderGraph, const int local)
    {
        std::erase_if(shaderGraph.locals, [local](const auto& other) { return other.id == local; });
    }

    void PruneLocalVariables(graph::ShaderGraph& shaderGraph)
    {
        std::erase_if(shaderGraph.locals, [&shaderGraph](const auto& local)
        {
            const bool orphaned = local.parent != 0 && !Find(shaderGraph, local.parent);
            return orphaned || (!local.function.empty() && std::ranges::none_of(shaderGraph.nodes, [&local](const auto& node)
            {
                return node.function == local.function;
            }));
        });
    }
}
