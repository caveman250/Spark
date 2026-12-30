#include "ShaderGraphNodes.h"

#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/reflect/Util.h"

namespace se::asset::shader::graph
{
    using ast::AstType;
    using Kind = ShaderGraphNodeKind;

    const std::vector<ShaderPortDef>& GetInputPortDefs(const ShaderType stage)
    {
        static const std::vector<ShaderPortDef> vertex = {
            { "VertexPos", AstType::Vec3 },
            { "VertexUV", AstType::Vec2 },
            { "VertexNormal", AstType::Vec3 },
            { "VertexBoneIndices", AstType::IVec4 },
            { "VertexBoneWeights", AstType::Vec4 }
        };
        static const std::vector<ShaderPortDef> fragment = {
            { "FragmentUV", AstType::Vec2 },
            { "FragmentNormal", AstType::Vec3 },
            { "FragmentWorldPos", AstType::Vec4 },
            { "FragColor", AstType::Vec4 },
            { "FragMetallic", AstType::Float },
            { "FragSmoothness", AstType::Float },
            { "FragOcclusion", AstType::Float },
            { "FragEmission", AstType::Vec3 }
        };
        return stage == ShaderType::Vertex ? vertex : fragment;
    }

    const std::vector<ShaderPortDef>& GetOutputPortDefs(const ShaderType stage)
    {
        static const std::vector<ShaderPortDef> vertex = {
            { "FinalVertexPos", AstType::Vec4 },
            { "FragmentWorldPos", AstType::Vec4 },
            { "FragmentNormal", AstType::Vec3 },
            { "FragmentUV", AstType::Vec2 }
        };
        static const std::vector<ShaderPortDef> fragment = {
            { "FragColor", AstType::Vec4 },
            { "FragMetallic", AstType::Float },
            { "FragSmoothness", AstType::Float },
            { "FragOcclusion", AstType::Float },
            { "FragEmission", AstType::Vec3 }
        };
        return stage == ShaderType::Vertex ? vertex : fragment;
    }

    const std::vector<ShaderFunctionDef>& GetFunctionDefs()
    {
        static const std::vector<ShaderFunctionDef> functions = {
            { "abs", { "x" } },
            { "normalize", { "x" }, FunctionRule::Vector },
            { "fwidth", { "x" }, FunctionRule::ScalarOrVec2 },
            { "mod", { "a", "b" } },
            { "reflect", { "i", "n" }, FunctionRule::Vector },
            { "smoothstep", { "min", "max", "x" } },
            { "lerp", { "a", "b", "t" }, FunctionRule::Lerp },
            { "length", { "x" }, FunctionRule::Length },
            { "dot", { "a", "b" }, FunctionRule::Dot },
            { "clamp", { "x", "min", "max" }, FunctionRule::AllFloat },
            { "min", { "a", "b" }, FunctionRule::AllFloat },
            { "max", { "a", "b" }, FunctionRule::AllFloat },
            { "pow", { "x", "y" }, FunctionRule::AllFloat },
            { "sqrt", { "x" }, FunctionRule::AllFloat },
            { "fract", { "x" }, FunctionRule::AllFloat },
            { "step", { "edge", "x" }, FunctionRule::AllFloat },
            { "atan2", { "y", "x" }, FunctionRule::AllFloat },
            { "dfdx", { "x" }, FunctionRule::AllFloat },
            { "dfdy", { "x" }, FunctionRule::AllFloat }
        };
        return functions;
    }

    const ShaderFunctionDef* FindFunctionDef(const std::string& name)
    {
        const auto it = std::ranges::find(GetFunctionDefs(), name, &ShaderFunctionDef::name);
        return it == GetFunctionDefs().end() ? nullptr : &*it;
    }

    std::string GetNodePort(const ShaderGraphNode& node, const size_t index)
    {
        return index < node.ports.size() ? node.ports[index] : std::string{};
    }

    std::string GetDefaultLocalValue(const std::string& type)
    {
        static const std::map<std::string, std::string> defaults = {
            { "float", "0.0" },
            { "int", "0" },
            { "vec2", "vec2(0.0, 0.0)" },
            { "vec3", "vec3(0.0, 0.0, 0.0)" },
            { "vec4", "vec4(0.0, 0.0, 0.0, 0.0)" },
            { "ivec2", "ivec2(0, 0)" },
            { "ivec3", "ivec3(0, 0, 0)" },
            { "ivec4", "ivec4(0, 0, 0, 0)" },
            { "mat3", "mat3(1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0)" }
        };
        const auto it = defaults.find(type);
        return it == defaults.end() ? std::string{} : it->second;
    }

    bool HasStatements(const ShaderGraph& graph)
    {
        return std::ranges::any_of(graph.nodes, [](const ShaderGraphNode& node)
        {
            if (!node.function.empty())
            {
                return false;
            }
            switch (node.kind)
            {
                case Kind::Assign:
                case Kind::If:
                case Kind::For:
                case Kind::Return:
                case Kind::Scope:
                case Kind::Evaluate: return true;
                default: return false;
            }
        });
    }

    std::vector<ShaderParameter> GetParameters(const ShaderGraphNode& node)
    {
        std::vector<ShaderParameter> ret = {};
        for (size_t i = 1; i < node.ports.size(); ++i)
        {
            const auto space = node.ports[i].find_last_of(' ');
            ret.push_back({ space == std::string::npos ? "float" : node.ports[i].substr(0, space), node.ports[i].substr(space + 1) });
        }
        return ret;
    }

    std::vector<std::string> GetInputPins(const ShaderGraphNode& node, const bool hasStatements)
    {
        const bool indexed = !GetNodePort(node, 2).empty();
        switch (node.kind)
        {
            case Kind::Output:
            {
                auto pins = node.ports;
                if (hasStatements)
                {
                    pins.insert(pins.begin(), "in");
                }
                return pins;
            }
            case Kind::Uniform:
                return indexed ? std::vector<std::string>{ "index" } : std::vector<std::string>{};
            case Kind::TextureCompare:
                return indexed ? std::vector<std::string>{ "index", "uv", "compare" } : std::vector<std::string>{ "uv", "compare" };
            case Kind::TextureSample:
                return indexed ? std::vector<std::string>{ "index", "uv" } : std::vector<std::string>{ "uv" };
            case Kind::Operator: return { "a", "b" };
            case Kind::Split:
            case Kind::Reroute: return { "value" };
            case Kind::FunctionEntry:
            case Kind::Setting:
            case Kind::Variable: return {};
            case Kind::Assign:
                return node.ports.empty() ? std::vector<std::string>{ "in", "target", "value" } : std::vector<std::string>{ "in", "value" };
            case Kind::If: return { "in", "condition" };
            case Kind::For: return { "in", "start", "end", "step" };
            case Kind::Return:
            case Kind::Evaluate: return { "in", "value" };
            case Kind::Scope: return { "in" };
            case Kind::Member: return { "value" };
            case Kind::Index: return { "array", "index" };
            case Kind::Call: return node.ports;
            case Kind::Function:
            {
                const auto* function = FindFunctionDef(node.name);
                return function ? function->inputs : std::vector<std::string>{};
            }
            case Kind::Combine:
                if (node.name == "vec2") return { "x", "y" };
                if (node.name == "vec3") return { "x", "y", "z" };
                return { "x", "y", "z", "w" };
            default: return {};
        }
    }

    std::vector<std::string> GetOutputPins(const ShaderGraphNode& node, const bool hasStatements)
    {
        switch (node.kind)
        {
            case Kind::Entry:
            {
                auto pins = node.ports;
                if (hasStatements)
                {
                    pins.insert(pins.begin(), "then");
                }
                return pins;
            }
            case Kind::Output: return {};
            case Kind::TextureSample: return { "rgba", "rgb", "r", "g", "b", "a" };
            case Kind::Split: return { "x", "y", "z", "w" };
            case Kind::Operator:
            case Kind::Function:
            case Kind::Combine:
            case Kind::Call: return { "result" };
            case Kind::FunctionEntry:
            {
                std::vector<std::string> pins = { "then" };
                for (const auto& parameter : GetParameters(node))
                {
                    pins.push_back(parameter.name);
                }
                return pins;
            }
            case Kind::Assign:
            case Kind::Return:
            case Kind::Evaluate: return { "then" };
            case Kind::If: return { "true", "false", "then" };
            case Kind::For:
            case Kind::Scope: return { "body", "then" };
            default: return { "value" };
        }
    }

    std::vector<std::string> GetVisibleVariables(const ShaderGraph& graph, const ShaderGraphNode& node)
    {
        std::vector<std::string> ret = {};
        const auto add = [&ret](const std::string& name)
        {
            if (!name.empty() && !std::ranges::contains(ret, name))
            {
                ret.push_back(name);
            }
        };
        const auto find = [&graph](const int id) -> const ShaderGraphNode*
        {
            const auto it = std::ranges::find(graph.nodes, id, &ShaderGraphNode::id);
            return it == graph.nodes.end() ? nullptr : &*it;
        };

        std::set<int> consumers = {};
        std::vector<int> pending = { node.id };
        while (!pending.empty())
        {
            const int id = pending.back();
            pending.pop_back();
            for (const auto& link : graph.links)
            {
                if (link.fromNode != id || link.toPin == "in")
                {
                    continue;
                }
                const auto* target = find(link.toNode);
                if (target && GetSectionPins(*target).empty() && consumers.insert(target->id).second)
                {
                    pending.push_back(target->id);
                }
            }
        }

        int parent = node.parent;
        std::string section = node.section;
        for (size_t depth = 0; depth <= graph.nodes.size(); ++depth)
        {
            for (const auto& local : graph.locals)
            {
                if (local.function == node.function && local.parent == parent && local.section == section)
                {
                    add(local.name);
                }
            }
            const auto* container = parent != 0 ? find(parent) : nullptr;
            if (!container)
            {
                break;
            }
            parent = container->parent;
            section = container->section;
        }

        for (const auto& other : graph.nodes)
        {
            if (other.kind == Kind::FunctionEntry && other.function == node.function)
            {
                for (const auto& parameter : GetParameters(other))
                {
                    add(parameter.name);
                }
            }
        }
        for (const auto& constant : graph.constants)
        {
            add(constant.name);
        }
        return ret;
    }

    std::vector<std::string> GetAssignableVariables(const ShaderGraph& graph, const ShaderGraphNode& node)
    {
        auto ret = GetVisibleVariables(graph, node);
        std::erase_if(ret, [&graph](const std::string& name)
        {
            return std::ranges::any_of(graph.constants, [&name](const auto& other) { return other.name == name; });
        });
        return ret;
    }

    static const ShaderGraphNode* FindTargetSource(const ShaderGraph& graph, const int node)
    {
        int id = node;
        std::string pin = "target";
        for (size_t i = 0; i <= graph.nodes.size(); ++i)
        {
            const auto link = std::ranges::find_if(graph.links, [id, &pin](const ShaderGraphLink& other)
            {
                return other.toNode == id && other.toPin == pin;
            });
            if (link == graph.links.end())
            {
                return nullptr;
            }
            const auto source = std::ranges::find(graph.nodes, link->fromNode, &ShaderGraphNode::id);
            if (source == graph.nodes.end() || source->kind != Kind::Reroute)
            {
                return source == graph.nodes.end() ? nullptr : &*source;
            }
            id = source->id;
            pin = "value";
        }
        return nullptr;
    }

    bool CanSelectAssignTarget(const ShaderGraph& graph, const ShaderGraphNode& node)
    {
        const auto* source = FindTargetSource(graph, node.id);
        return node.kind == Kind::Assign && (!node.ports.empty() || !source || source->kind == Kind::Variable);
    }

    std::string GetAssignedVariable(const ShaderGraph& graph, const ShaderGraphNode& node)
    {
        if (!node.ports.empty())
        {
            return node.ports[0];
        }
        const auto* source = FindTargetSource(graph, node.id);
        return source && source->kind == Kind::Variable ? source->name : std::string{};
    }

    void SetAssignedVariable(ShaderGraph& graph, const int node, const std::string& name)
    {
        const auto target = std::ranges::find(graph.nodes, node, &ShaderGraphNode::id);
        if (target == graph.nodes.end() || name.empty())
        {
            return;
        }
        target->ports = { name };

        int id = node;
        std::string pin = "target";
        while (true)
        {
            const auto link = std::ranges::find_if(graph.links, [id, &pin](const ShaderGraphLink& other)
            {
                return other.toNode == id && other.toPin == pin;
            });
            if (link == graph.links.end())
            {
                return;
            }
            id = link->fromNode;
            pin = "value";
            graph.links.erase(link);

            const auto source = std::ranges::find(graph.nodes, id, &ShaderGraphNode::id);
            const bool used = std::ranges::any_of(graph.links, [id](const ShaderGraphLink& other) { return other.fromNode == id; });
            if (used || source == graph.nodes.end() || (source->kind != Kind::Variable && source->kind != Kind::Reroute))
            {
                return;
            }
            const bool reroute = source->kind == Kind::Reroute;
            if (!reroute)
            {
                graph.nodes.erase(source);
                return;
            }
            const auto next = std::ranges::find_if(graph.links, [id](const ShaderGraphLink& other) { return other.toNode == id; });
            const int upstream = next == graph.links.end() ? 0 : next->fromNode;
            std::erase_if(graph.nodes, [id](const ShaderGraphNode& other) { return other.id == id; });
            if (upstream == 0)
            {
                return;
            }
            graph.links.erase(next);
            id = upstream;
            const auto variable = std::ranges::find(graph.nodes, id, &ShaderGraphNode::id);
            if (variable != graph.nodes.end() && variable->kind == Kind::Variable &&
                std::ranges::none_of(graph.links, [id](const ShaderGraphLink& other) { return other.fromNode == id; }))
            {
                graph.nodes.erase(variable);
            }
            return;
        }
    }

    std::vector<std::string> GetSectionPins(const ShaderGraphNode& node)
    {
        switch (node.kind)
        {
            case Kind::If: return { "true", "false" };
            case Kind::For:
            case Kind::Scope: return { "body" };
            default: return {};
        }
    }

    std::vector<std::string> GetSectionDataPins(const ShaderGraphNode& node)
    {
        return node.kind == Kind::For ? std::vector<std::string>{ "index" } : std::vector<std::string>{};
    }

    std::string GetSectionLabel(const std::string& pin)
    {
        return pin == "true" ? "If" : pin == "false" ? "Else" : "Body";
    }

    std::string GetNodeTitle(const ShaderGraphNode& node)
    {
        switch (node.kind)
        {
            case Kind::Entry: return "Entry";
            case Kind::Output: return "Output";
            case Kind::Constant: return "Constant " + node.name;
            case Kind::Uniform: return "Uniform " + node.name;
            case Kind::TextureSample: return "Texture Sample " + node.name;
            case Kind::Split: return "Split";
            case Kind::Combine: return "Make " + node.name;
            case Kind::Setting: return "Setting " + node.name;
            case Kind::TextureCompare: return "Texture Compare " + node.name;
            case Kind::FunctionEntry: return "Function " + node.name;
            case Kind::Assign: return node.ports.empty() ? "Assign " + node.name : "Set " + node.ports[0] + " " + node.name;
            case Kind::If: return "If";
            case Kind::For: return "For";
            case Kind::Return: return "Return";
            case Kind::Scope: return "Scope";
            case Kind::Evaluate: return "Evaluate";
            case Kind::Variable: return "Variable " + node.name;
            case Kind::Member: return "Member " + node.name;
            case Kind::Reroute: return "Reroute";
            case Kind::Index: return "Index";
            default: return node.name;
        }
    }

    static std::string Join(const std::vector<std::string>& items, const size_t first)
    {
        std::string ret = {};
        for (size_t i = first; i < items.size(); ++i)
        {
            ret += (i == first ? "" : ", ") + items[i];
        }
        return ret;
    }

    static std::vector<std::string> SplitList(const std::string& text)
    {
        std::vector<std::string> ret = {};
        for (const auto part : std::views::split(text, ','))
        {
            std::string item(part.begin(), part.end());
            const auto first = item.find_first_not_of(' ');
            if (first == std::string::npos)
            {
                continue;
            }
            ret.push_back(item.substr(first, item.find_last_not_of(' ') - first + 1));
        }
        return ret;
    }

    std::vector<std::pair<std::string, std::string>> GetNodeFields(const ShaderGraphNode& node)
    {
        switch (node.kind)
        {
            case Kind::Uniform:
                return { { "name", node.name }, { "type", GetNodePort(node, 0).empty() ? "float" : GetNodePort(node, 0) },
                         { "size", GetNodePort(node, 2) }, { "flags", GetNodePort(node, 1) } };
            case Kind::TextureSample:
                return { { "name", node.name }, { "size", GetNodePort(node, 2) }, { "flags", GetNodePort(node, 1) } };
            case Kind::Setting:
                return { { "name", node.name }, { "type", GetNodePort(node, 0) }, { "flags", GetNodePort(node, 1) } };
            case Kind::TextureCompare:
                return { { "name", node.name }, { "type", GetNodePort(node, 0) }, { "size", GetNodePort(node, 2) },
                         { "flags", GetNodePort(node, 1) } };
            case Kind::FunctionEntry:
                return { { "name", node.name }, { "returns", GetNodePort(node, 0) } };
            case Kind::Assign: return { { "op", node.name } };
            case Kind::For: return { { "compare", GetNodePort(node, 2) }, { "step op", GetNodePort(node, 1) } };
            case Kind::Variable:
            case Kind::Member: return { { "name", node.name } };
            case Kind::Call: return { { "name", node.name }, { "args", Join(node.ports, 0) } };
            default: return {};
        }
    }

    void SetNodeField(ShaderGraphNode& node, const int field, const std::string& text)
    {
        const auto setPort = [&node, &text](const size_t index)
        {
            node.ports.resize(std::max(node.ports.size(), index + 1));
            node.ports[index] = text;
        };
        switch (node.kind)
        {
            case Kind::Uniform:
            case Kind::TextureCompare:
                if (field == 0) node.name = text;
                else setPort(field == 1 ? 0 : field == 2 ? 2 : 1);
                break;
            case Kind::TextureSample:
                if (field == 0) node.name = text;
                else setPort(field == 1 ? 2 : 1);
                break;
            case Kind::Setting:
                if (field == 0) node.name = text;
                else setPort(field == 1 ? 0 : 1);
                break;
            case Kind::FunctionEntry:
                if (field == 0) node.name = text;
                else setPort(0);
                break;
            case Kind::For:
                setPort(field == 0 ? 2 : 1);
                break;
            case Kind::Call:
                if (field == 0) node.name = text;
                else node.ports = SplitList(text);
                break;
            default:
                node.name = text;
                break;
        }
    }

    std::string GetPortType(const ShaderGraph& graph, const ShaderGraphNode& node, const std::string& port)
    {
        for (const auto& entry : node.types)
        {
            if (entry.starts_with(port + " "))
            {
                return entry.substr(port.size() + 1);
            }
        }
        const auto& defs = node.kind == Kind::Entry ? GetInputPortDefs(graph.stage) : GetOutputPortDefs(graph.stage);
        const auto def = std::ranges::find(defs, port, &ShaderPortDef::name);
        return def == defs.end() ? std::string{} : ast::TypeUtil::TypeToGlsl(def->type);
    }

    int AddShaderGraphNode(ShaderGraph& graph, const Kind kind, const std::string& name, const math::Vec2& position)
    {
        ShaderGraphNode node = {};
        for (const auto& other : graph.nodes)
        {
            node.id = std::max(node.id, other.id);
        }
        node.id++;
        node.kind = kind;
        node.name = name;
        node.position = position;
        if (kind == Kind::Uniform || kind == Kind::Setting)
        {
            node.ports = { "float" };
        }
        if (kind == Kind::TextureCompare)
        {
            node.ports = { "sampler2DDepth" };
        }
        graph.nodes.push_back(node);
        return node.id;
    }

    ShaderGraphNode* FindShaderGraphNode(ShaderGraph& graph, const int id)
    {
        const auto it = std::ranges::find(graph.nodes, id, &ShaderGraphNode::id);
        return it == graph.nodes.end() ? nullptr : &*it;
    }

    static void Link(ShaderGraph& graph, const int fromNode, const std::string& fromPin, const int toNode, const std::string& toPin)
    {
        ShaderGraphLink link = {};
        link.fromNode = fromNode;
        link.fromPin = fromPin;
        link.toNode = toNode;
        link.toPin = toPin;
        graph.links.push_back(link);
    }

    ShaderGraph CreateDefaultShaderGraph(const ShaderType stage)
    {
        ShaderGraph graph = {};
        graph.stage = stage;
        const int entry = AddShaderGraphNode(graph, Kind::Entry, "", { 20.f, 30.f });
        const int output = AddShaderGraphNode(graph, Kind::Output, "", { stage == ShaderType::Vertex ? 620.f : 420.f, 30.f });

        if (stage == ShaderType::Fragment)
        {
            FindShaderGraphNode(graph, entry)->ports = { "FragmentUV" };
            FindShaderGraphNode(graph, output)->ports = { "FragColor" };
            const int colour = AddShaderGraphNode(graph, Kind::Constant, "vec4", { 210.f, 30.f });
            FindShaderGraphNode(graph, colour)->value = { 0.8f, 0.8f, 0.8f, 1.f };
            Link(graph, colour, "value", output, "FragColor");
            return graph;
        }

        FindShaderGraphNode(graph, entry)->ports = { "VertexPos", "VertexUV", "VertexNormal" };
        FindShaderGraphNode(graph, output)->ports = { "FinalVertexPos", "FragmentUV", "FragmentNormal", "FragmentWorldPos" };
        const int proj = AddShaderGraphNode(graph, Kind::Uniform, "proj", { 20.f, 170.f });
        const int view = AddShaderGraphNode(graph, Kind::Uniform, "view", { 20.f, 240.f });
        const int model = AddShaderGraphNode(graph, Kind::Uniform, "model", { 20.f, 310.f });
        for (const int matrix : { proj, view, model })
        {
            FindShaderGraphNode(graph, matrix)->ports = { "mat4", "internal" };
        }
        const int projView = AddShaderGraphNode(graph, Kind::Operator, "*", { 170.f, 170.f });
        const int mvp = AddShaderGraphNode(graph, Kind::Operator, "*", { 320.f, 200.f });
        const int position = AddShaderGraphNode(graph, Kind::Operator, "*", { 470.f, 70.f });
        const int worldPosition = AddShaderGraphNode(graph, Kind::Operator, "*", { 320.f, 300.f });
        const int split = AddShaderGraphNode(graph, Kind::Split, "", { 20.f, 390.f });
        const int direction = AddShaderGraphNode(graph, Kind::Combine, "vec4", { 170.f, 390.f });
        const int normal = AddShaderGraphNode(graph, Kind::Operator, "*", { 320.f, 400.f });
        Link(graph, proj, "value", projView, "a");
        Link(graph, view, "value", projView, "b");
        Link(graph, projView, "result", mvp, "a");
        Link(graph, model, "value", mvp, "b");
        Link(graph, mvp, "result", position, "a");
        Link(graph, entry, "VertexPos", position, "b");
        Link(graph, model, "value", worldPosition, "a");
        Link(graph, entry, "VertexPos", worldPosition, "b");
        Link(graph, entry, "VertexNormal", split, "value");
        Link(graph, split, "x", direction, "x");
        Link(graph, split, "y", direction, "y");
        Link(graph, split, "z", direction, "z");
        Link(graph, model, "value", normal, "a");
        Link(graph, direction, "result", normal, "b");
        Link(graph, position, "result", output, "FinalVertexPos");
        Link(graph, entry, "VertexUV", output, "FragmentUV");
        Link(graph, normal, "result", output, "FragmentNormal");
        Link(graph, worldPosition, "result", output, "FragmentWorldPos");
        return graph;
    }

    ShaderGraph CollapseReroutes(const ShaderGraph& graph)
    {
        std::set<int> reroutes = {};
        for (const auto& node : graph.nodes)
        {
            if (node.kind == Kind::Reroute)
            {
                reroutes.insert(node.id);
            }
        }
        std::map<int, const ShaderGraphLink*> sources = {};
        for (const auto& link : graph.links)
        {
            if (reroutes.contains(link.toNode))
            {
                sources[link.toNode] = &link;
            }
        }

        ShaderGraph ret = graph;
        std::erase_if(ret.nodes, [&reroutes](const ShaderGraphNode& node) { return reroutes.contains(node.id); });
        ret.links.clear();
        for (const auto& link : graph.links)
        {
            if (reroutes.contains(link.toNode))
            {
                continue;
            }
            const ShaderGraphLink* source = &link;
            std::set<int> visited = {};
            while (source && reroutes.contains(source->fromNode))
            {
                const auto it = sources.find(source->fromNode);
                source = it != sources.end() && visited.insert(source->fromNode).second ? it->second : nullptr;
            }
            if (source)
            {
                ShaderGraphLink resolved = link;
                resolved.fromNode = source->fromNode;
                resolved.fromPin = source->fromPin;
                ret.links.push_back(resolved);
            }
        }
        return ret;
    }

    void RemoveRerouteNode(ShaderGraph& graph, const int id)
    {
        const auto source = std::ranges::find(graph.links, id, &ShaderGraphLink::toNode);
        if (source != graph.links.end())
        {
            const ShaderGraphLink from = *source;
            for (auto& link : graph.links)
            {
                if (link.fromNode == id)
                {
                    link.fromNode = from.fromNode;
                    link.fromPin = from.fromPin;
                }
            }
        }
        std::erase_if(graph.links, [id](const ShaderGraphLink& link) { return link.fromNode == id || link.toNode == id; });
        std::erase_if(graph.nodes, [id](const ShaderGraphNode& node) { return node.id == id; });
    }

    std::string SerialiseShaderGraph(const ShaderGraph& graph)
    {
        return reflect::SerialiseType<ShaderGraph>(&graph)->ToJson().dump(4);
    }

    std::optional<ShaderGraph> ParseShaderGraph(const std::string& text)
    {
        const auto json = nlohmann::json::parse(text, nullptr, false);
        if (json.is_discarded() || !json.contains("root"))
        {
            return std::nullopt;
        }

        ShaderGraph graph = {};
        reflect::DeserialiseType<ShaderGraph>(binary::Database::FromJson(json), graph);
        return graph;
    }
}
