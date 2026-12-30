#include "ShaderGraphCompiler.h"

#if SPARK_EDITOR

#include "ShaderGraphNodes.h"
#include "ShaderGraphRouter.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/asset/shader/compiler/Builtins.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"

#include <charconv>

namespace se::asset::shader::graph
{
    using ast::TypeUtil;
    using Kind = ShaderGraphNodeKind;

    static constexpr int AtomPrecedence = 100;
    static constexpr int UnaryPrecedence = 7;

    struct GraphValue
    {
        std::string text = {};
        std::string type = {};
        int precedence = AtomPrecedence;
        bool intLiteral = false;
    };

    struct GraphContext
    {
        const ShaderGraph& graph;
        std::map<int, const ShaderGraphNode*> nodes = {};
        std::map<std::pair<int, std::string>, const ShaderGraphLink*> inputs = {};
        std::map<std::pair<int, std::string>, int> next = {};
        std::map<int, int> consumers = {};
        std::map<std::string, std::string> settings = {};
        std::map<std::string, std::string> uniforms = {};
        std::map<std::string, std::string> ports = {};
        std::map<std::string, std::string> variables = {};
        std::set<std::string> usedNames = {};
        std::map<int, GraphValue> temps = {};
        std::string pending = {};
        std::string indent = {};
        std::set<int> visiting = {};
        std::string error = {};
        const ShaderGraphNode* entry = nullptr;
        const ShaderGraphNode* output = nullptr;
        int temporaries = 0;
        bool allowTemps = false;
        bool inMain = false;
        std::map<int, GraphValue> loops = {};
    };

    static int ComponentCount(const std::string& type)
    {
        if (type == "float" || type == "int") return 1;
        if (type == "vec2" || type == "ivec2") return 2;
        if (type == "vec3" || type == "ivec3") return 3;
        if (type == "vec4" || type == "ivec4") return 4;
        return 0;
    }

    static bool IsFloatVector(const std::string& type)
    {
        return type.starts_with("vec");
    }

    static std::string VectorType(const int components)
    {
        return components > 1 ? std::format("vec{}", components) : "float";
    }

    static std::string FormatFloat(const float value)
    {
        std::array<char, 64> buffer = {};
        const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::fixed);
        std::string text(buffer.data(), result.ptr);
        if (!text.contains('.'))
        {
            text += ".0";
        }
        return text;
    }

    static std::string FormatSigned(const float value)
    {
        return value < 0.f ? "(-" + FormatFloat(-value) + ")" : FormatFloat(value);
    }

    static std::string Wrap(const GraphValue& value, const int minimum)
    {
        return value.precedence < minimum ? "(" + value.text + ")" : value.text;
    }

    static bool IsIdentifier(const std::string& text)
    {
        return !text.empty() && !std::isdigit(static_cast<unsigned char>(text.front())) &&
            std::ranges::all_of(text, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
    }

    static bool IsSimpleIndex(const std::string& text)
    {
        return !text.empty() && std::ranges::all_of(text, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
    }

    static std::nullopt_t Fail(GraphContext& context, const std::string& error)
    {
        if (context.error.empty())
        {
            context.error = error;
        }
        return std::nullopt;
    }

    static std::optional<GraphValue> MakeTemp(GraphContext& context, const GraphValue& value)
    {
        if (!context.allowTemps || value.type.empty())
        {
            return Fail(context, std::format("Store '{}' in a local variable first", value.text));
        }
        std::string name = {};
        do
        {
            name = std::format("g{}", context.temporaries++);
        } while (context.usedNames.contains(name));
        context.pending += std::format("{}{} {} = {};\n", context.indent, value.type, name, value.text);
        return GraphValue{ name, value.type };
    }

    static std::optional<GraphValue> Identifier(GraphContext& context, const GraphValue& value)
    {
        return IsIdentifier(value.text) ? std::optional(value) : MakeTemp(context, value);
    }

    static std::optional<GraphValue> Coerce(GraphContext& context, const GraphValue& value, const std::string& target)
    {
        if (value.type.empty() || target.empty() || value.type == target)
        {
            return value;
        }

        const int from = ComponentCount(value.type);
        const int to = ComponentCount(target);
        if (value.intLiteral && target != "int")
        {
            return Coerce(context, { value.text + ".0", "float" }, target);
        }
        if (value.type == "int" && target == "float")
        {
            return value;
        }

        std::optional<GraphValue> source = value;
        const bool swizzled = IsFloatVector(value.type) && to > 0 && from > to;
        const bool splatted = value.type == "float" && IsFloatVector(target);
        if ((swizzled && value.precedence < AtomPrecedence) || (splatted && !IsSimpleIndex(value.text)))
        {
            source = MakeTemp(context, value);
            if (!source)
            {
                return std::nullopt;
            }
        }
        if (swizzled)
        {
            return GraphValue{ source->text + (to == 1 ? ".x" : to == 2 ? ".xy" : ".xyz"), target };
        }
        if (splatted)
        {
            std::string text = target + "(" + source->text;
            for (int i = 1; i < to; ++i)
            {
                text += ", " + source->text;
            }
            return GraphValue{ text + ")", target };
        }
        if (value.type == "vec3" && target == "vec4")
        {
            return GraphValue{ std::format("vec4({}, 1.0)", value.text), target };
        }
        return Fail(context, std::format("Cannot convert {} to {}", value.type, target));
    }

    static std::optional<GraphValue> Emit(GraphContext& context, const ShaderGraphNode& node, const std::string& pin);

    static std::optional<GraphValue> Input(GraphContext& context, const ShaderGraphNode& node, const std::string& pin,
                                           const bool required = true)
    {
        const auto link = context.inputs.find({ node.id, pin });
        if (link != context.inputs.end())
        {
            if (const auto source = context.nodes.find(link->second->fromNode); source != context.nodes.end())
            {
                return Emit(context, *source->second, link->second->fromPin);
            }
        }
        if (required)
        {
            return Fail(context, std::format("{}: connect the {} input", GetNodeTitle(node), pin));
        }
        return std::nullopt;
    }

    static bool DeclarePort(GraphContext& context, const ShaderGraphNode& node, const std::string& port)
    {
        const bool isEntry = node.kind == Kind::Entry;
        const auto type = GetPortType(context.graph, node, port);
        if (type.empty())
        {
            Fail(context, std::format("{}: unknown port {}", GetNodeTitle(node), port));
            return false;
        }
        const auto name = (isEntry ? "in_" : "out_") + port;
        context.ports[name] = std::format("port({}) {} {} {};", port, isEntry ? "in" : "out", type, name);
        return true;
    }

    static bool Declare(GraphContext& context, std::map<std::string, std::string>& declarations,
                        const std::string& name, const std::string& declaration)
    {
        const auto [it, inserted] = declarations.insert({ name, declaration });
        if (!inserted && it->second != declaration)
        {
            Fail(context, std::format("'{}' is declared in two different ways", name));
            return false;
        }
        return true;
    }

    static bool DeclareUniform(GraphContext& context, const std::string& name, const std::string& type,
                               const std::string& flags, const std::string& size)
    {
        if (!IsIdentifier(name) || name.starts_with("in_") || name.starts_with("out_") || compiler::Builtins::IsBuiltin(name))
        {
            Fail(context, std::format("'{}' is not a valid uniform name", name));
            return false;
        }

        std::string declaration = "uniform " + (flags.empty() ? "" : flags + " ") + type + " " + name;
        if (!size.empty())
        {
            declaration += "[" + size + "]";
            const bool constant = std::ranges::contains(context.graph.constants, size, &ShaderGraphConstant::name);
            if (IsIdentifier(size) && !constant && !context.settings.contains(size))
            {
                const auto setting = std::ranges::find_if(context.graph.nodes, [&size](const auto& node)
                {
                    return node.kind == Kind::Setting && node.name == size;
                });
                context.settings[size] = setting == context.graph.nodes.end()
                    ? std::format("setting internal int {};", size)
                    : std::format("setting {}{} {};", GetNodePort(*setting, 1).empty() ? "" : GetNodePort(*setting, 1) + " ",
                                  GetNodePort(*setting, 0), size);
            }
        }
        return Declare(context, context.uniforms, name, declaration + ";");
    }

    static std::optional<std::string> ElementName(GraphContext& context, const ShaderGraphNode& node)
    {
        if (GetNodePort(node, 2).empty())
        {
            return node.name;
        }
        auto index = Input(context, node, "index");
        if (index && !IsSimpleIndex(index->text))
        {
            index = MakeTemp(context, *index);
        }
        if (!index)
        {
            return std::nullopt;
        }
        return node.name + "[" + index->text + "]";
    }

    static int OperatorPrecedence(const std::string& op)
    {
        if (op == "*" || op == "/") return 6;
        if (op == "+" || op == "-") return 5;
        if (op == "&&") return 3;
        if (op == "||") return 2;
        return 4;
    }

    static std::optional<GraphValue> EmitOperator(GraphContext& context, const ShaderGraphNode& node)
    {
        auto a = Input(context, node, "a", false);
        auto b = Input(context, node, "b", false);
        if (!context.error.empty())
        {
            return std::nullopt;
        }
        if (!a && b && node.name == "-")
        {
            return GraphValue{ "(-" + Wrap(*b, UnaryPrecedence) + ")", b->type };
        }

        const GraphValue fallback = { node.name == "*" || node.name == "/" ? "1.0" : "0.0", "float" };
        if (!a) a = fallback;
        if (!b) b = fallback;

        const bool arithmetic = OperatorPrecedence(node.name) >= 5;
        std::string type = {};
        if (!arithmetic)
        {
            type = "bool";
        }
        else if (a->type.starts_with("mat") || b->type.starts_with("mat"))
        {
            for (auto* value : { &a, &b })
            {
                if (IsFloatVector((*value)->type) && (*value)->type != "vec4" && a->type != "mat3" && b->type != "mat3")
                {
                    *value = Coerce(context, **value, "vec4");
                    if (!*value)
                    {
                        return std::nullopt;
                    }
                }
            }
            type = IsFloatVector(a->type) ? a->type : b->type;
        }
        else if (ComponentCount(a->type) > 1 || ComponentCount(b->type) > 1)
        {
            type = ComponentCount(a->type) > 1 ? a->type : b->type;
        }
        else if (!a->type.empty() && !b->type.empty())
        {
            type = a->type == "int" && b->type == "int" ? "int" : "float";
        }

        const int precedence = OperatorPrecedence(node.name);
        return GraphValue{ std::format("{} {} {}", Wrap(*a, precedence), node.name, Wrap(*b, precedence + 1)), type, precedence };
    }

    static std::optional<GraphValue> EmitFunction(GraphContext& context, const ShaderGraphNode& node)
    {
        const auto* function = FindFunctionDef(node.name);
        if (!function)
        {
            return Fail(context, "Unknown function " + node.name);
        }

        std::vector<GraphValue> inputs = {};
        for (const auto& pin : function->inputs)
        {
            const auto value = Input(context, node, pin, false);
            if (!context.error.empty())
            {
                return std::nullopt;
            }
            inputs.push_back(value.value_or(GraphValue{ "0.0", "float" }));
        }

        const bool isLerp = function->rule == FunctionRule::Lerp;
        std::string type = "float";
        bool known = true;
        for (size_t i = 0; i < inputs.size(); ++i)
        {
            known &= !inputs[i].type.empty();
            if (function->rule == FunctionRule::AllFloat || (isLerp && i == 2) || ComponentCount(inputs[i].type) <= 1)
            {
                continue;
            }
            if (type != "float" && type != inputs[i].type)
            {
                return Fail(context, std::format("{}: cannot mix {} and {}", node.name, type, inputs[i].type));
            }
            type = inputs[i].type;
        }
        const bool needsVector = function->rule == FunctionRule::Vector || function->rule == FunctionRule::Length ||
            function->rule == FunctionRule::Dot;
        if (needsVector && type == "float")
        {
            type = "vec3";
        }

        const bool hasIntVariable = std::ranges::any_of(inputs, [](const auto& v) { return v.type == "int" && !v.intLiteral; });
        std::string text = node.name + "(";
        for (size_t i = 0; i < inputs.size(); ++i)
        {
            std::optional<GraphValue> value = inputs[i];
            if (known && !(inputs[i].intLiteral && hasIntVariable))
            {
                value = Coerce(context, inputs[i], isLerp && i == 2 ? "float" : type);
            }
            if (!value)
            {
                return std::nullopt;
            }
            text += (i == 0 ? "" : ", ") + value->text;
        }

        const bool scalar = function->rule == FunctionRule::Length || function->rule == FunctionRule::Dot;
        return GraphValue{ text + ")", scalar ? "float" : known ? type : "" };
    }

    static std::string CallType(const GraphContext& context, const std::string& name, const std::vector<GraphValue>& arguments)
    {
        if (ComponentCount(name) > 0 || name.starts_with("mat"))
        {
            return name;
        }
        if (name == "texture")
        {
            return "vec4";
        }
        if (name.starts_with("textureCompare"))
        {
            return "float";
        }
        if ((name == "transpose" || name == "inverse") && !arguments.empty())
        {
            return arguments.front().type;
        }
        for (const auto* node : context.nodes | std::views::values)
        {
            if (node->kind == Kind::FunctionEntry && node->name == name)
            {
                return GetNodePort(*node, 0);
            }
        }
        return {};
    }

    static std::optional<GraphValue> Member(GraphContext& context, GraphValue value, const std::string& member)
    {
        const bool accessible = value.precedence == AtomPrecedence && !value.text.starts_with("(") &&
            !std::isdigit(static_cast<unsigned char>(value.text.front()));
        if (!accessible)
        {
            const auto temp = MakeTemp(context, value);
            if (!temp)
            {
                return std::nullopt;
            }
            value = *temp;
        }
        const bool integer = value.type.starts_with("ivec");
        const std::string component = integer ? "int" : "float";
        const int count = static_cast<int>(member.size());
        return GraphValue{ value.text + "." + member, count == 1 ? component : (integer ? "ivec" : "vec") + std::to_string(count) };
    }

    static std::optional<GraphValue> VariableValue(GraphContext& context, const std::string& name)
    {
        for (const auto* ports : { context.entry, context.output })
        {
            const std::string prefix = ports == context.entry ? "in_" : "out_";
            if (ports && name.starts_with(prefix) && std::ranges::contains(ports->ports, name.substr(prefix.size())))
            {
                if (!DeclarePort(context, *ports, name.substr(prefix.size())))
                {
                    return std::nullopt;
                }
                return GraphValue{ name, GetPortType(context.graph, *ports, name.substr(prefix.size())) };
            }
        }
        const auto type = context.variables.find(name);
        return GraphValue{ name, type == context.variables.end() ? "" : type->second };
    }

    static std::optional<GraphValue> EmitBase(GraphContext& context, const ShaderGraphNode& node, const std::string& pin)
    {
        switch (node.kind)
        {
            case Kind::Entry:
            {
                if (!DeclarePort(context, node, pin))
                {
                    return std::nullopt;
                }
                return GraphValue{ "in_" + pin, GetPortType(context.graph, node, pin) };
            }
            case Kind::FunctionEntry:
            {
                const auto parameters = GetParameters(node);
                const auto parameter = std::ranges::find(parameters, pin, &ShaderParameter::name);
                if (parameter == parameters.end())
                {
                    return Fail(context, std::format("{} has no parameter '{}'", GetNodeTitle(node), pin));
                }
                return GraphValue{ parameter->name, parameter->type };
            }
            case Kind::Variable: return VariableValue(context, node.name);
            case Kind::Constant:
            {
                if (node.name == "int")
                {
                    const int value = static_cast<int>(node.value.x);
                    return GraphValue{ value < 0 ? std::format("(-{})", -value) : std::to_string(value), "int", AtomPrecedence, value >= 0 };
                }
                const float values[] = { node.value.x, node.value.y, node.value.z, node.value.w };
                const int count = ComponentCount(node.name);
                if (count <= 1)
                {
                    return GraphValue{ FormatSigned(values[0]), "float" };
                }
                std::string text = node.name + "(" + FormatSigned(values[0]);
                for (int i = 1; i < count; ++i)
                {
                    text += ", " + FormatSigned(values[i]);
                }
                return GraphValue{ text + ")", node.name };
            }
            case Kind::Uniform:
            {
                const auto type = node.ports.empty() ? std::string("float") : node.ports.front();
                if (!DeclareUniform(context, node.name, type, GetNodePort(node, 1), GetNodePort(node, 2)))
                {
                    return std::nullopt;
                }
                const auto name = ElementName(context, node);
                if (!name)
                {
                    return std::nullopt;
                }
                return GraphValue{ *name, type };
            }
            case Kind::Setting:
            {
                const auto flags = GetNodePort(node, 1);
                if (!Declare(context, context.settings, node.name,
                             std::format("setting {}{} {};", flags.empty() ? "" : flags + " ", GetNodePort(node, 0), node.name)))
                {
                    return std::nullopt;
                }
                return GraphValue{ node.name, GetNodePort(node, 0) };
            }
            case Kind::TextureSample:
            case Kind::TextureCompare:
            {
                const bool compare = node.kind == Kind::TextureCompare;
                const auto type = GetNodePort(node, 0).empty() ? std::string("sampler2D") : GetNodePort(node, 0);
                if (!DeclareUniform(context, node.name, type, GetNodePort(node, 1), GetNodePort(node, 2)))
                {
                    return std::nullopt;
                }
                const auto sampler = ElementName(context, node);
                auto uv = Input(context, node, "uv", compare);
                if (!sampler || !context.error.empty())
                {
                    return std::nullopt;
                }
                if (!uv)
                {
                    if (context.graph.stage != ShaderType::Fragment)
                    {
                        return Fail(context, "Texture Sample: connect the uv input");
                    }
                    context.ports["in_FragmentUV"] = "port(FragmentUV) in vec2 in_FragmentUV;";
                    uv = GraphValue{ "in_FragmentUV", "vec2" };
                }

                const bool cube = type.contains("Cube");
                uv = Coerce(context, *uv, cube ? "vec3" : "vec2");
                if (uv)
                {
                    uv = Identifier(context, *uv);
                }
                if (!uv)
                {
                    return std::nullopt;
                }
                if (!compare)
                {
                    return GraphValue{ std::format("texture({}, {})", *sampler, uv->text), "vec4" };
                }

                auto reference = Input(context, node, "compare");
                if (reference)
                {
                    reference = Identifier(context, *reference);
                }
                if (!reference)
                {
                    return std::nullopt;
                }
                return GraphValue{ std::format("{}({}, {}, {})", cube ? "textureCompareCube" : "textureCompare", *sampler, uv->text,
                                               reference->text), "float" };
            }
            case Kind::Operator:
                return EmitOperator(context, node);
            case Kind::Function:
                return EmitFunction(context, node);
            case Kind::Combine:
            {
                std::string text = node.name + "(";
                const auto pins = GetInputPins(node);
                for (size_t i = 0; i < pins.size(); ++i)
                {
                    auto value = Input(context, node, pins[i], false);
                    if (!context.error.empty())
                    {
                        return std::nullopt;
                    }
                    value = Coerce(context, value.value_or(GraphValue{ "0.0", "float" }), "float");
                    if (!value)
                    {
                        return std::nullopt;
                    }
                    text += (i == 0 ? "" : ", ") + value->text;
                }
                return GraphValue{ text + ")", node.name };
            }
            case Kind::Call:
            {
                std::vector<GraphValue> arguments = {};
                std::string text = node.name + "(";
                for (const auto& argument : GetInputPins(node))
                {
                    const auto value = Input(context, node, argument);
                    if (!value)
                    {
                        return std::nullopt;
                    }
                    text += (arguments.empty() ? "" : ", ") + value->text;
                    arguments.push_back(*value);
                }
                return GraphValue{ text + ")", CallType(context, node.name, arguments) };
            }
            case Kind::Member:
            case Kind::Split:
            {
                const auto value = Input(context, node, "value");
                if (!value)
                {
                    return std::nullopt;
                }
                return Member(context, *value, node.kind == Kind::Split ? pin : node.name);
            }
            case Kind::Index:
            {
                const auto array = Input(context, node, "array");
                auto index = Input(context, node, "index");
                if (index && !IsSimpleIndex(index->text))
                {
                    index = MakeTemp(context, *index);
                }
                if (!array || !index)
                {
                    return std::nullopt;
                }
                const std::string type = array->type.starts_with("mat") ? "vec" + array->type.substr(3) : array->type;
                return GraphValue{ array->text + "[" + index->text + "]", type };
            }
            default:
                return Fail(context, std::format("{} has no value", GetNodeTitle(node)));
        }
    }

    static bool IsWorthSharing(const Kind kind)
    {
        return kind == Kind::Operator || kind == Kind::Function || kind == Kind::Call || kind == Kind::Combine ||
            kind == Kind::TextureSample || kind == Kind::TextureCompare;
    }

    static int CountUses(const ShaderGraph& graph, const int id, const size_t depth = 0)
    {
        int uses = 0;
        for (const auto& link : graph.links)
        {
            if (link.fromNode != id || link.toPin == "in")
            {
                continue;
            }
            const auto target = std::ranges::find(graph.nodes, link.toNode, &ShaderGraphNode::id);
            const bool passes = target != graph.nodes.end() && (target->kind == Kind::Split || target->kind == Kind::Member);
            uses += passes && depth < graph.nodes.size() ? CountUses(graph, link.toNode, depth + 1) : 1;
        }
        return uses;
    }

    static std::optional<GraphValue> Emit(GraphContext& context, const ShaderGraphNode& node, const std::string& pin)
    {
        if (node.kind == Kind::For)
        {
            const auto loop = context.loops.find(node.id);
            if (loop == context.loops.end())
            {
                return Fail(context, "For: the index pin can only be used inside its loop");
            }
            return loop->second;
        }
        std::optional<GraphValue> value = {};
        if (const auto temp = context.temps.find(node.id); temp != context.temps.end())
        {
            value = temp->second;
        }
        else
        {
            if (!context.visiting.insert(node.id).second)
            {
                return Fail(context, std::format("{}: the graph contains a loop", GetNodeTitle(node)));
            }
            value = EmitBase(context, node, pin);
            context.visiting.erase(node.id);

            const auto consumers = context.consumers.find(node.id);
            if (value && context.allowTemps && !value->type.empty() && IsWorthSharing(node.kind) &&
                consumers != context.consumers.end() && consumers->second > 1)
            {
                value = MakeTemp(context, *value);
                if (value)
                {
                    context.temps[node.id] = *value;
                }
            }
        }

        if (value && node.kind == Kind::TextureSample && pin != "rgba")
        {
            return Member(context, *value, pin);
        }
        return value;
    }

    static void BeginStatement(GraphContext& context, const std::string& indent)
    {
        context.indent = indent;
        context.temps.clear();
        context.pending.clear();
        context.allowTemps = true;
    }

    static std::string LoopName(const GraphContext& context, const ShaderGraphNode& node)
    {
        const std::string base = node.name.empty() ? "i" : node.name;
        const auto taken = [&context, &node](const std::string& name)
        {
            return context.variables.contains(name) ||
                std::ranges::any_of(context.graph.locals,
                                    [&](const auto& local) { return local.function == node.function && local.name == name; }) ||
                std::ranges::any_of(context.loops, [&name](const auto& loop) { return loop.second.text == name; });
        };
        std::string name = base;
        for (int i = 1; taken(name); ++i)
        {
            name = std::format("{}_{}", base, i);
        }
        return name;
    }

    static void DeclareLocals(GraphContext& context, const std::string& function, const int container, const std::string& section,
                              const std::string& indent, std::string& out)
    {
        for (const auto& local : context.graph.locals)
        {
            if (local.function != function || local.parent != container || (container != 0 && local.section != section))
            {
                continue;
            }
            const auto value = local.value.find_first_not_of(' ') == std::string::npos ? GetDefaultLocalValue(local.type) : local.value;
            if (!IsIdentifier(local.name) || value.contains(';'))
            {
                context.error = std::format("Local variable '{}' needs a valid name and a single value", local.name);
                return;
            }
            out += indent + local.type + " " + local.name + (value.empty() ? "" : " = " + value) + ";\n";
            context.variables[local.name] = local.type;
        }
    }

    static void EmitOutputs(GraphContext& context, const std::string& indent, std::string& out)
    {
        if (!context.output)
        {
            return;
        }
        BeginStatement(context, indent);
        std::string assignments = {};
        for (const auto& port : context.output->ports)
        {
            auto value = Input(context, *context.output, port, false);
            if (value)
            {
                value = Coerce(context, *value, GetPortType(context.graph, *context.output, port));
            }
            if (value && DeclarePort(context, *context.output, port))
            {
                assignments += std::format("{}out_{} = {};\n", indent, port, value->text);
            }
        }
        out += context.pending + assignments;
    }

    static void EmitChain(GraphContext& context, int id, const std::string& pin, const std::string& indent, std::string& out)
    {
        std::set<int> seen = {};
        std::string output = pin;
        while (context.error.empty())
        {
            const auto link = context.next.find({ id, output });
            if (link == context.next.end())
            {
                return;
            }
            const auto found = context.nodes.find(link->second);
            if (found == context.nodes.end() || found->second->kind == Kind::Output)
            {
                return;
            }
            const auto& node = *found->second;
            id = node.id;
            output = "then";
            if (!seen.insert(id).second || context.visiting.contains(id))
            {
                context.error = std::format("{}: the statements form a loop", GetNodeTitle(node));
                return;
            }

            const auto block = [&](const std::string& blockPin)
            {
                out += indent + "{\n";
                DeclareLocals(context, node.function, node.id, blockPin, indent + "    ", out);
                context.visiting.insert(node.id);
                EmitChain(context, node.id, blockPin, indent + "    ", out);
                context.visiting.erase(node.id);
                out += indent + "}\n";
            };
            const auto line = [&](const std::string& text)
            {
                out += context.pending + indent + text + "\n";
                context.pending.clear();
            };

            BeginStatement(context, indent);
            switch (node.kind)
            {
                case Kind::Assign:
                {
                    const auto target = node.ports.empty() ? Input(context, node, "target") : VariableValue(context, node.ports[0]);
                    const auto value = Input(context, node, "value");
                    if (target && value)
                    {
                        line(std::format("{} {} {};", target->text, node.name, value->text));
                    }
                    break;
                }
                case Kind::If:
                    if (const auto condition = Input(context, node, "condition"))
                    {
                        line("if (" + condition->text + ")");
                        block("true");
                        if (context.next.contains({ node.id, "false" }))
                        {
                            out += indent + "else\n";
                            block("false");
                        }
                    }
                    break;
                case Kind::For:
                {
                    const auto start = Input(context, node, "start");
                    context.temps.clear();
                    context.allowTemps = false;
                    const auto end = Input(context, node, "end");
                    const auto step = Input(context, node, "step");
                    if (start && end && step)
                    {
                        std::string type = GetNodePort(node, 0).empty() ? "int" : GetNodePort(node, 0);
                        type = type == "int" && start->type == "float" ? "float" : type;
                        const auto name = LoopName(context, node);
                        const auto literal = [&type](const GraphValue& value)
                        {
                            return value.intLiteral && type == "float" ? value.text + ".0" : value.text;
                        };
                        line(std::format("for ({} {} = {}; {} {} {}; {} {} {})", type, name, literal(*start), name,
                                         GetNodePort(node, 2).empty() ? "<" : GetNodePort(node, 2), literal(*end), name,
                                         GetNodePort(node, 1), literal(*step)));
                        context.loops[node.id] = GraphValue{ name, type };
                        block("body");
                        context.loops.erase(node.id);
                    }
                    break;
                }
                case Kind::Return:
                {
                    const auto value = Input(context, node, "value", false);
                    const auto text = value ? "return " + value->text + ";" : std::string("return;");
                    const auto pending = std::exchange(context.pending, {});
                    out += pending;
                    if (context.inMain)
                    {
                        EmitOutputs(context, indent, out);
                    }
                    out += indent + text + "\n";
                    break;
                }
                case Kind::Scope:
                    block("body");
                    break;
                case Kind::Evaluate:
                    if (const auto value = Input(context, node, "value"))
                    {
                        line(value->text + ";");
                    }
                    break;
                default:
                    context.error = std::format("{} is not a statement", GetNodeTitle(node));
                    break;
            }
        }
    }

    std::optional<std::string> GenerateShaderGraphSource(const ShaderGraph& authored, std::string& outError)
    {
        if (const auto errors = ValidateShaderGraphScopes(authored); !errors.empty())
        {
            outError = errors.begin()->second;
            return std::nullopt;
        }
        const ShaderGraph graph = CollapseReroutes(authored);
        GraphContext context = { .graph = graph };
        std::vector<const ShaderGraphNode*> ordered = {};
        for (const auto& node : graph.nodes)
        {
            context.nodes[node.id] = &node;
            ordered.push_back(&node);
            if (node.kind == Kind::Entry) context.entry = &node;
            if (node.kind == Kind::Output) context.output = &node;
            if (node.kind == Kind::For || node.kind == Kind::Uniform || node.kind == Kind::Setting)
            {
                context.usedNames.insert(node.name);
            }
        }
        std::ranges::sort(ordered, {}, &ShaderGraphNode::id);
        for (const auto& local : graph.locals)
        {
            context.usedNames.insert(local.name);
        }
        for (const auto& link : graph.links)
        {
            if (link.toPin == "in")
            {
                context.next.insert({ { link.fromNode, link.fromPin }, link.toNode });
                continue;
            }
            context.inputs[{ link.toNode, link.toPin }] = &link;
        }

        for (const auto& link : graph.links)
        {
            if (context.inputs.contains({ link.toNode, link.toPin }))
            {
                context.consumers[link.fromNode] = CountUses(graph, link.fromNode);
            }
        }

        if (!context.output && std::ranges::none_of(graph.nodes, [](const auto& node) { return node.kind == Kind::FunctionEntry; }))
        {
            outError = "The graph has no output node";
            return std::nullopt;
        }
        if (graph.stage == ShaderType::Vertex && context.output && !HasStatements(graph) &&
            std::ranges::contains(context.output->ports, "FinalVertexPos") &&
            !context.inputs.contains({ context.output->id, "FinalVertexPos" }))
        {
            outError = "Output: connect FinalVertexPos";
            return std::nullopt;
        }

        std::string constants = {};
        for (const auto& constant : graph.constants)
        {
            if (!IsIdentifier(constant.name) || context.variables.contains(constant.name))
            {
                outError = std::format("'{}' is not a valid constant name, or is used twice", constant.name);
                return std::nullopt;
            }
            if (constant.value.find_first_not_of(' ') == std::string::npos || constant.value.contains(';'))
            {
                outError = std::format("Constant {} needs a single value", constant.name);
                return std::nullopt;
            }
            constants += std::format("const {} {} = {};\n", constant.type, constant.name, constant.value);
            context.variables[constant.name] = constant.type;
            context.usedNames.insert(constant.name);
        }
        const auto globals = context.variables;

        std::vector<const ShaderGraphNode*> definitions = {};
        std::set<int> defined = {};
        const std::function<void(const ShaderGraphNode*)> define = [&](const ShaderGraphNode* function)
        {
            if (!defined.insert(function->id).second)
            {
                return;
            }
            for (const auto* call : ordered)
            {
                if (call->kind != Kind::Call || call->function != function->name)
                {
                    continue;
                }
                for (const auto* other : ordered)
                {
                    if (other->kind == Kind::FunctionEntry && other->name == call->name)
                    {
                        define(other);
                    }
                }
            }
            definitions.push_back(function);
        };
        for (const auto* node : ordered)
        {
            if (node->kind == Kind::FunctionEntry)
            {
                define(node);
            }
        }

        std::string functions = {};
        for (const auto* node : definitions)
        {
            context.variables = globals;
            functions += "\n" + GetNodePort(*node, 0) + " " + node->name + "(";
            const auto parameters = GetParameters(*node);
            for (size_t i = 0; i < parameters.size(); ++i)
            {
                functions += std::format("{}{} {}", i == 0 ? "" : ", ", parameters[i].type, parameters[i].name);
                context.variables[parameters[i].name] = parameters[i].type;
            }
            functions += ")\n{\n";
            DeclareLocals(context, node->function, 0, {}, "    ", functions);
            EmitChain(context, node->id, "then", "    ", functions);
            functions += "}\n";
        }

        std::string main = {};
        if (context.output)
        {
            context.variables = globals;
            context.inMain = true;
            main = "\nvoid main()\n{\n";
            DeclareLocals(context, {}, 0, {}, "    ", main);
            if (context.entry)
            {
                EmitChain(context, context.entry->id, "then", "    ", main);
            }
            EmitOutputs(context, "    ", main);
            main += "}\n";
        }

        if (!context.error.empty())
        {
            outError = context.error;
            return std::nullopt;
        }

        std::string source = graph.stage == ShaderType::Vertex ? "SSL_VERTEX\n\n" : "SSL_FRAGMENT\n\n";
        for (const auto& declaration : context.settings | std::views::values)
        {
            source += declaration + "\n";
        }
        source += constants;
        for (const auto* declarations : { &context.uniforms, &context.ports })
        {
            for (const auto& declaration : *declarations | std::views::values)
            {
                source += declaration + "\n";
            }
        }
        return source + functions + main;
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
