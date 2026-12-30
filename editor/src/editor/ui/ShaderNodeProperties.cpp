#include "ShaderNodeProperties.h"

#include "util/ShaderGraphDeclarationsUtil.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/reflect/TypeResolver.h"

namespace se::editor::ui
{
    namespace graph = asset::shader::graph;
    using Kind = graph::ShaderGraphNodeKind;

    static constexpr const char* TypeNames[] = { "float", "int", "bool", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4",
                                                 "mat3", "mat4", "sampler2D", "void" };
    static constexpr const char* DepthSamplerNames[] = { "sampler2DDepth", "samplerCubeDepth" };
    static constexpr size_t MaxParameters = 64;

    static ShaderValueType ToValueType(const std::string& name)
    {
        const auto it = std::ranges::find(TypeNames, name);
        return it == std::end(TypeNames) ? ShaderValueType::Float : static_cast<ShaderValueType>(it - std::begin(TypeNames));
    }

    static bool IsTypeLabel(const std::string& label)
    {
        return label == "type" || label == "returns";
    }

    static bool IsDeclaringKind(const Kind kind)
    {
        return kind == Kind::Uniform || kind == Kind::Setting || kind == Kind::TextureSample || kind == Kind::TextureCompare;
    }

    static bool IsVariableField(const ShaderNodeProperties& properties, const size_t field)
    {
        return (IsDeclaringKind(properties.kind) && properties.labels[field] == "name") || properties.kind == Kind::Variable || (properties.kind == Kind::Assign && properties.labels[field] == "variable");
    }

    ShaderNodeValues ReadShaderNode(const graph::ShaderGraph& shaderGraph, const graph::ShaderGraphNode& node,
                                    ShaderNodeProperties& properties)
    {
        ShaderNodeValues values = {};
        properties.kind = node.kind;
        properties.labels.clear();
        properties.portNames.clear();
        properties.variable.options.clear();
        if (node.kind == Kind::Variable)
        {
            properties.variable.options = graph::GetVisibleVariables(shaderGraph, node);
            if (!std::ranges::contains(properties.variable.options, node.name))
            {
                properties.variable.options.push_back(node.name);
            }
        }

        if (IsDeclaringKind(node.kind))
        {
            properties.variable.options = util::GetDeclarationOptions(shaderGraph, node);
        }

        if (node.kind == Kind::Entry || node.kind == Kind::Output)
        {
            const auto& defs = node.kind == Kind::Entry ? graph::GetInputPortDefs(shaderGraph.stage)
                                                        : graph::GetOutputPortDefs(shaderGraph.stage);
            for (const auto& def : defs)
            {
                properties.portNames.push_back(def.name);
            }
            for (const auto& port : node.ports)
            {
                if (!std::ranges::contains(properties.portNames, port))
                {
                    properties.portNames.push_back(port);
                }
            }
            for (const auto& port : properties.portNames)
            {
                values.ports.push_back(std::ranges::contains(node.ports, port));
            }
            return values;
        }

        const bool userCall = node.kind == Kind::Call && std::ranges::any_of(shaderGraph.nodes, [&node](const auto& other)
        {
            return other.kind == Kind::FunctionEntry && other.name == node.name;
        });
        if (graph::CanSelectAssignTarget(shaderGraph, node))
        {
            const auto current = graph::GetAssignedVariable(shaderGraph, node);
            properties.variable.options = graph::GetAssignableVariables(shaderGraph, node);
            if (!current.empty() && !std::ranges::contains(properties.variable.options, current))
            {
                properties.variable.options.push_back(current);
            }
            properties.labels.emplace_back("variable");
            values.fields.push_back(current);
        }
        if (node.kind != Kind::Constant && !userCall)
        {
            for (const auto& [label, value] : graph::GetNodeFields(node))
            {
                properties.labels.push_back(label);
                values.fields.push_back(value);
            }
        }
        if (node.kind == Kind::FunctionEntry)
        {
            for (const auto& [type, name] : graph::GetParameters(node))
            {
                values.parameters.emplace_back(type, name);
            }
        }
        return values;
    }

    void ShowShaderNode(ShaderNodeProperties& properties, const ShaderNodeValues& values)
    {
        properties.text.resize(std::max(properties.text.size(), values.fields.size()));
        for (size_t i = 0; i < values.fields.size(); ++i)
        {
            properties.text[i] = values.fields[i];
            if (IsVariableField(properties, i))
            {
                properties.variable.name = values.fields[i];
            }
            if (properties.labels[i] == "flags")
            {
                properties.internal = values.fields[i] == "internal";
                properties.shared = values.fields[i] == "shared";
            }
            if (IsTypeLabel(properties.labels[i]))
            {
                if (properties.kind == Kind::TextureCompare)
                {
                    properties.samplerType = values.fields[i] == DepthSamplerNames[1] ? ShaderDepthSamplerType::SamplerCubeDepth
                                                                                     : ShaderDepthSamplerType::Sampler2DDepth;
                }
                else
                {
                    properties.type = ToValueType(values.fields[i]);
                }
            }
        }

        properties.parameters.reserve(MaxParameters);
        properties.parameters.resize(values.parameters.size());
        for (size_t i = 0; i < values.parameters.size(); ++i)
        {
            properties.parameters[i].type = ToValueType(values.parameters[i].first);
            properties.parameters[i].name = values.parameters[i].second;
        }

        properties.ports.resize(std::max(properties.ports.size(), values.ports.size()));
        for (size_t i = 0; i < values.ports.size(); ++i)
        {
            properties.ports[i] = values.ports[i];
        }

        properties.source = values;
        properties.shown = EditedShaderNode(properties);
    }

    ShaderNodeValues EditedShaderNode(const ShaderNodeProperties& properties)
    {
        ShaderNodeValues values = {};
        for (size_t i = 0; i < properties.labels.size(); ++i)
        {
            if (IsVariableField(properties, i))
            {
                values.fields.push_back(properties.variable.name);
            }
            else if (properties.labels[i] == "flags")
            {
                const bool wasInternal = i < properties.source.fields.size() && properties.source.fields[i] == "internal";
                const bool shared = properties.shared && !(properties.internal && !wasInternal);
                values.fields.emplace_back(shared ? "shared" : properties.internal ? "internal" : "");
            }
            else if (!IsTypeLabel(properties.labels[i]))
            {
                values.fields.push_back(properties.text[i]);
            }
            else if (properties.kind == Kind::TextureCompare)
            {
                values.fields.emplace_back(DepthSamplerNames[static_cast<size_t>(properties.samplerType)]);
            }
            else
            {
                values.fields.emplace_back(TypeNames[static_cast<size_t>(properties.type)]);
            }
        }
        for (const auto& parameter : properties.parameters)
        {
            values.parameters.emplace_back(TypeNames[static_cast<size_t>(parameter.type)], parameter.name);
        }
        if (properties.kind == Kind::Entry || properties.kind == Kind::Output)
        {
            values.ports.assign(properties.ports.begin(), properties.ports.begin() + static_cast<std::ptrdiff_t>(properties.portNames.size()));
        }
        return values;
    }

    PropertyList CreateShaderNodePropertyList(const std::string& title, ShaderNodeProperties& properties)
    {
        PropertyList list = { .title = title };
        const auto add = [&list](const std::string& name, reflect::Type* type, void* value)
        {
            list.properties.push_back({
                .name = name,
                .type = type,
                .value = value,
                .anchors = { 0.f, 1.f, 0.f, 0.f },
                .collapsed = false,
                .constructTitle = true
            });
        };

        for (size_t i = 0; i < properties.labels.size(); ++i)
        {
            const auto& label = properties.labels[i];
            if (IsVariableField(properties, i))
            {
                add(label, reflect::TypeResolver<ShaderVariableProperty>::Get(), &properties.variable);
            }
            else if (label == "flags")
            {
                add("internal", reflect::TypeResolver<bool>::Get(), &properties.internal);
                if (properties.kind != Kind::Setting)
                {
                    add("shared", reflect::TypeResolver<bool>::Get(), &properties.shared);
                }
            }
            else if (!IsTypeLabel(label))
            {
                add(label, reflect::TypeResolver<std::string>::Get(), &properties.text[i]);
            }
            else if (properties.kind == Kind::TextureCompare)
            {
                add(label, reflect::TypeResolver<ShaderDepthSamplerType>::Get(), &properties.samplerType);
            }
            else
            {
                add(label, reflect::TypeResolver<ShaderValueType>::Get(), &properties.type);
            }
        }
        if (properties.kind == Kind::FunctionEntry)
        {
            add("parameters", reflect::TypeResolver<std::vector<ShaderParameterProperty>>::Get(), &properties.parameters);
        }
        for (size_t i = 0; i < properties.portNames.size(); ++i)
        {
            add(properties.portNames[i], reflect::TypeResolver<bool>::Get(), &properties.ports[i]);
        }
        return list;
    }
}
