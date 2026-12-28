#include "ShaderGraphCompiler.h"

#if SPARK_EDITOR

#include "ShaderGraphNodes.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/asset/shader/compiler/Builtins.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"

namespace se::asset::shader::graph
{
    using ast::AstType;
    using ast::TypeUtil;
    using Kind = ShaderGraphNodeKind;

    struct GraphValue
    {
        std::string expression = {};
        AstType type = AstType::Float;
    };

    struct GraphContext
    {
        const ShaderGraph& graph;
        std::map<int, std::map<std::string, GraphValue>> values = {};
        std::set<int> visiting = {};
        std::map<std::string, std::string> declarations = {};
        std::string body = {};
        std::string error = {};
        int temporaries = 0;
    };

    static int ComponentCount(const AstType type)
    {
        switch (type)
        {
            case AstType::Int:
            case AstType::Float: return 1;
            case AstType::Vec2: return 2;
            case AstType::Vec3: return 3;
            case AstType::Vec4:
            case AstType::IVec4: return 4;
            default: return 0;
        }
    }

    static AstType VectorType(const int components)
    {
        switch (components)
        {
            case 2: return AstType::Vec2;
            case 3: return AstType::Vec3;
            case 4: return AstType::Vec4;
            default: return AstType::Float;
        }
    }

    static GraphValue Declare(GraphContext& context, const AstType type, const std::string& expression)
    {
        const auto name = std::format("g{}", context.temporaries++);
        context.body += std::format("    {} {} = {};\n", TypeUtil::TypeToGlsl(type), name, expression);
        return { name, type };
    }

    static GraphValue Literal(GraphContext& context, const float value)
    {
        if (value < 0.f)
        {
            return Declare(context, AstType::Float, std::format("0.0 - {:.6f}", -value));
        }
        return { std::format("{:.6f}", value), AstType::Float };
    }

    static std::optional<GraphValue> Coerce(GraphContext& context, const GraphValue& value, const AstType target)
    {
        if (value.type == target)
        {
            return value;
        }

        const int from = ComponentCount(value.type);
        const int to = ComponentCount(target);
        const bool fromFloatVector = from > 1 && value.type != AstType::IVec4;
        if (to == 1 && target == AstType::Float && fromFloatVector)
        {
            return Declare(context, target, value.expression + ".x");
        }
        if (value.type == AstType::Float && to > 1 && target != AstType::IVec4)
        {
            std::string expression = std::format("{}({}", TypeUtil::TypeToGlsl(target), value.expression);
            for (int i = 1; i < to; ++i)
            {
                expression += ", " + value.expression;
            }
            return Declare(context, target, expression + ")");
        }
        if (fromFloatVector && to > 1 && from > to)
        {
            return Declare(context, target, value.expression + (to == 2 ? ".xy" : ".xyz"));
        }
        if (value.type == AstType::Vec3 && target == AstType::Vec4)
        {
            return Declare(context, target, std::format("vec4({}, 1.0)", value.expression));
        }

        context.error = std::format("Cannot convert {} to {}", TypeUtil::TypeToGlsl(value.type), TypeUtil::TypeToGlsl(target));
        return std::nullopt;
    }

    static std::optional<AstType> CommonType(GraphContext& context, const std::vector<std::optional<GraphValue>>& values)
    {
        AstType result = AstType::Float;
        for (const auto& value : values)
        {
            if (!value || ComponentCount(value->type) <= 1)
            {
                continue;
            }
            if (result != AstType::Float && result != value->type)
            {
                context.error = std::format("Cannot mix {} and {}", TypeUtil::TypeToGlsl(result), TypeUtil::TypeToGlsl(value->type));
                return std::nullopt;
            }
            result = value->type;
        }
        return result;
    }

    static bool Emit(GraphContext& context, const ShaderGraphNode& node);

    static bool GetInput(GraphContext& context, const ShaderGraphNode& node, const std::string& pin, std::optional<GraphValue>& outValue)
    {
        outValue.reset();
        for (const auto& link : context.graph.links)
        {
            if (link.toNode != node.id || link.toPin != pin)
            {
                continue;
            }

            const auto source = std::ranges::find(context.graph.nodes, link.fromNode, &ShaderGraphNode::id);
            if (source == context.graph.nodes.end())
            {
                continue;
            }
            if (!Emit(context, *source))
            {
                return false;
            }

            const auto& outputs = context.values[source->id];
            if (const auto it = outputs.find(link.fromPin); it != outputs.end())
            {
                outValue = it->second;
            }
            return true;
        }
        return true;
    }

    static bool IsValidUniformName(const std::string& name)
    {
        const bool identifier = !name.empty() && !std::isdigit(static_cast<unsigned char>(name.front())) &&
            std::ranges::all_of(name, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
        const bool reserved = name.starts_with("in_") || name.starts_with("out_") ||
            (name.size() > 1 && name[0] == 'g' && std::isdigit(static_cast<unsigned char>(name[1])));
        return identifier && !reserved && !compiler::Builtins::IsBuiltin(name);
    }

    static bool DeclareUniform(GraphContext& context, const std::string& name, const std::string& declaration)
    {
        const auto [it, inserted] = context.declarations.insert({ name, declaration });
        if (!inserted && it->second != declaration)
        {
            context.error = std::format("'{}' is declared with two different types", name);
            return false;
        }
        return true;
    }

    static bool EmitOperator(GraphContext& context, const ShaderGraphNode& node)
    {
        std::optional<GraphValue> a, b;
        if (!GetInput(context, node, "a", a) || !GetInput(context, node, "b", b))
        {
            return false;
        }

        const float fallback = node.name == "*" || node.name == "/" ? 1.f : 0.f;
        if ((a && a->type == AstType::Mat4) || (b && b->type == AstType::Mat4))
        {
            if (node.name != "*" || !a || !b)
            {
                context.error = "Matrices can only be multiplied, and need both inputs";
                return false;
            }
            AstType result = AstType::Mat4;
            for (auto* value : { &a, &b })
            {
                if ((*value)->type != AstType::Mat4)
                {
                    *value = Coerce(context, **value, AstType::Vec4);
                    if (!*value)
                    {
                        return false;
                    }
                    result = AstType::Vec4;
                }
            }
            context.values[node.id]["result"] = Declare(context, result, std::format("{} * {}", (*a).expression, (*b).expression));
            return true;
        }

        const auto type = CommonType(context, { a, b });
        if (!type)
        {
            return false;
        }
        const auto left = a ? Coerce(context, *a, *type) : Coerce(context, Literal(context, fallback), *type);
        const auto right = b ? Coerce(context, *b, *type) : Coerce(context, Literal(context, fallback), *type);
        if (!left || !right)
        {
            return false;
        }
        context.values[node.id]["result"] = Declare(context, *type, std::format("{} {} {}", left->expression, node.name, right->expression));
        return true;
    }

    static bool EmitFunction(GraphContext& context, const ShaderGraphNode& node)
    {
        const auto* function = FindFunctionDef(node.name);
        if (!function)
        {
            context.error = "Unknown function " + node.name;
            return false;
        }

        std::vector<std::optional<GraphValue>> inputs(function->inputs.size());
        for (size_t i = 0; i < inputs.size(); ++i)
        {
            if (!GetInput(context, node, function->inputs[i], inputs[i]))
            {
                return false;
            }
        }

        const bool isLerp = function->rule == FunctionRule::Lerp;
        std::optional<AstType> type = AstType::Float;
        if (function->rule != FunctionRule::AllFloat)
        {
            type = CommonType(context, isLerp ? std::vector{ inputs[0], inputs[1] } : inputs);
        }
        if (!type)
        {
            return false;
        }

        const bool needsVector = function->rule == FunctionRule::Vector || function->rule == FunctionRule::Length ||
            function->rule == FunctionRule::Dot;
        if (needsVector && *type == AstType::Float)
        {
            type = AstType::Vec3;
        }
        if (function->rule == FunctionRule::ScalarOrVec2 && *type != AstType::Float && *type != AstType::Vec2)
        {
            context.error = "Only accepts a float or a vec2";
            return false;
        }

        std::string expression = node.name + "(";
        for (size_t i = 0; i < inputs.size(); ++i)
        {
            const auto value = inputs[i] ? *inputs[i] : Literal(context, 0.f);
            const auto converted = Coerce(context, value, isLerp && i == 2 ? AstType::Float : *type);
            if (!converted)
            {
                return false;
            }
            expression += (i == 0 ? "" : ", ") + converted->expression;
        }

        const bool scalarResult = function->rule == FunctionRule::Length || function->rule == FunctionRule::Dot;
        context.values[node.id]["result"] = Declare(context, scalarResult ? AstType::Float : *type, expression + ")");
        return true;
    }

    static bool EmitNode(GraphContext& context, const ShaderGraphNode& node)
    {
        auto& outputs = context.values[node.id];
        switch (node.kind)
        {
            case Kind::Entry:
            {
                const auto& defs = GetInputPortDefs(context.graph.stage);
                for (const auto& port : node.ports)
                {
                    const auto def = std::ranges::find(defs, port, &ShaderPortDef::name);
                    const bool used = std::ranges::any_of(context.graph.links, [&node, &port](const auto& link)
                    {
                        return link.fromNode == node.id && link.fromPin == port;
                    });
                    if (def != defs.end() && used)
                    {
                        context.declarations["in_" + port] = std::format("port({}) in {} in_{};", port, TypeUtil::TypeToGlsl(def->type), port);
                        outputs[port] = { "in_" + port, def->type };
                    }
                }
                return true;
            }
            case Kind::Constant:
            {
                const float components[] = { node.value.x, node.value.y, node.value.z, node.value.w };
                const int count = node.name == "vec2" ? 2 : node.name == "vec3" ? 3 : node.name == "vec4" ? 4 : 1;
                std::vector<std::string> literals;
                for (int i = 0; i < count; ++i)
                {
                    literals.push_back(Literal(context, components[i]).expression);
                }
                if (count == 1)
                {
                    outputs["value"] = { literals[0], AstType::Float };
                    return true;
                }
                std::string expression = node.name + "(" + literals[0];
                for (int i = 1; i < count; ++i)
                {
                    expression += ", " + literals[i];
                }
                outputs["value"] = Declare(context, VectorType(count), expression + ")");
                return true;
            }
            case Kind::Uniform:
            {
                const std::string type = node.ports.empty() ? "float" : node.ports.front();
                if (!IsValidUniformName(node.name))
                {
                    context.error = std::format("'{}' is not a valid uniform name", node.name);
                    return false;
                }
                outputs["value"] = { node.name, TypeUtil::GlslToType(type) };
                return DeclareUniform(context, node.name, std::format("uniform {} {};", type, node.name));
            }
            case Kind::Matrix:
            {
                if (context.graph.stage != ShaderType::Vertex)
                {
                    context.error = "Matrices are only available in vertex shaders";
                    return false;
                }
                outputs["value"] = { node.name, AstType::Mat4 };
                return DeclareUniform(context, node.name, std::format("uniform internal mat4 {};", node.name));
            }
            case Kind::TextureSample:
            {
                if (!IsValidUniformName(node.name))
                {
                    context.error = std::format("'{}' is not a valid texture name", node.name);
                    return false;
                }
                if (!DeclareUniform(context, node.name, std::format("uniform sampler2D {};", node.name)))
                {
                    return false;
                }

                std::optional<GraphValue> uv;
                if (!GetInput(context, node, "uv", uv))
                {
                    return false;
                }
                if (!uv)
                {
                    if (context.graph.stage != ShaderType::Fragment)
                    {
                        context.error = "Connect the uv input";
                        return false;
                    }
                    context.declarations["in_FragmentUV"] = "port(FragmentUV) in vec2 in_FragmentUV;";
                    uv = GraphValue{ "in_FragmentUV", AstType::Vec2 };
                }
                uv = Coerce(context, *uv, AstType::Vec2);
                if (!uv)
                {
                    return false;
                }

                const auto sample = Declare(context, AstType::Vec4, std::format("texture({}, {})", node.name, uv->expression));
                outputs["rgba"] = sample;
                outputs["rgb"] = Declare(context, AstType::Vec3, sample.expression + ".rgb");
                for (const auto* channel : { "r", "g", "b", "a" })
                {
                    outputs[channel] = Declare(context, AstType::Float, sample.expression + "." + channel);
                }
                return true;
            }
            case Kind::Operator:
                return EmitOperator(context, node);
            case Kind::Function:
                return EmitFunction(context, node);
            case Kind::Split:
            {
                std::optional<GraphValue> value;
                if (!GetInput(context, node, "value", value))
                {
                    return false;
                }
                if (!value)
                {
                    context.error = "Connect the value input";
                    return false;
                }
                const auto component = value->type == AstType::IVec4 ? AstType::Int : AstType::Float;
                const char* names[] = { "x", "y", "z", "w" };
                for (int i = 0; i < ComponentCount(value->type) && ComponentCount(value->type) > 1; ++i)
                {
                    outputs[names[i]] = Declare(context, component, value->expression + "." + names[i]);
                }
                return true;
            }
            case Kind::Combine:
            {
                const auto pins = GetInputPins(node);
                std::string expression = node.name + "(";
                for (size_t i = 0; i < pins.size(); ++i)
                {
                    std::optional<GraphValue> value;
                    if (!GetInput(context, node, pins[i], value))
                    {
                        return false;
                    }
                    const auto converted = Coerce(context, value ? *value : Literal(context, 0.f), AstType::Float);
                    if (!converted)
                    {
                        return false;
                    }
                    expression += (i == 0 ? "" : ", ") + converted->expression;
                }
                outputs["result"] = Declare(context, VectorType(static_cast<int>(pins.size())), expression + ")");
                return true;
            }
            default:
                return true;
        }
    }

    static bool Emit(GraphContext& context, const ShaderGraphNode& node)
    {
        if (context.values.contains(node.id) && !context.visiting.contains(node.id))
        {
            return true;
        }
        if (!context.visiting.insert(node.id).second)
        {
            context.error = std::format("{}: the graph contains a loop", GetNodeTitle(node));
            return false;
        }

        const bool result = EmitNode(context, node);
        context.visiting.erase(node.id);
        if (!result && !context.error.empty() && !context.error.contains(": "))
        {
            context.error = std::format("{}: {}", GetNodeTitle(node), context.error);
        }
        return result;
    }

    std::optional<std::string> GenerateShaderGraphSource(const ShaderGraph& graph, std::string& outError)
    {
        GraphContext context = { .graph = graph };
        const auto output = std::ranges::find(graph.nodes, Kind::Output, &ShaderGraphNode::kind);
        if (output == graph.nodes.end())
        {
            outError = "The graph has no output node";
            return std::nullopt;
        }

        const auto& defs = GetOutputPortDefs(graph.stage);
        std::string assignments = {};
        bool writesPosition = false;
        for (const auto& port : output->ports)
        {
            const auto def = std::ranges::find(defs, port, &ShaderPortDef::name);
            if (def == defs.end())
            {
                continue;
            }

            std::optional<GraphValue> value;
            if (GetInput(context, *output, port, value) && value)
            {
                value = Coerce(context, *value, def->type);
            }
            if (!context.error.empty())
            {
                outError = context.error;
                return std::nullopt;
            }
            if (!value)
            {
                continue;
            }

            writesPosition |= port == "FinalVertexPos";
            context.declarations["out_" + port] = std::format("port({}) out {} out_{};", port, TypeUtil::TypeToGlsl(def->type), port);
            assignments += std::format("    out_{} = {};\n", port, value->expression);
        }

        if (graph.stage == ShaderType::Vertex && !writesPosition)
        {
            outError = "Output: connect FinalVertexPos";
            return std::nullopt;
        }

        std::string source = graph.stage == ShaderType::Vertex ? "SSL_VERTEX\n\n" : "SSL_FRAGMENT\n\n";
        for (const auto& declaration : context.declarations | std::views::values)
        {
            source += declaration + "\n";
        }
        return source + "\nvoid main()\n{\n" + context.body + assignments + "}\n";
    }

    std::optional<Shader> CompileShaderGraph(const ShaderGraph& graph, std::string& outError)
    {
        const auto source = GenerateShaderGraphSource(graph, outError);
        if (!source)
        {
            return std::nullopt;
        }
        return ShaderCompiler::CompileShaderSource(*source, outError);
    }
}

#endif
