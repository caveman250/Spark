#include "ShaderGraphViewUtil.h"

#include "engine/asset/shader/graph/ShaderGraphNodes.h"

namespace se::editor::ui::util
{
    namespace graph = asset::shader::graph;
    using Kind = graph::ShaderGraphNodeKind;
    using se::ui::components::NodeGraphComponent;
    using se::ui::components::NodeGraphNode;

    static int ConstantSize(const std::string& type)
    {
        return type == "vec2" ? 2 : type == "vec3" ? 3 : type == "vec4" ? 4 : 1;
    }

    static std::string FormatConstant(const graph::ShaderGraphNode& node)
    {
        const float values[] = { node.value.x, node.value.y, node.value.z, node.value.w };
        std::string ret = std::format("{}", values[0]);
        for (int i = 1; i < ConstantSize(node.name); ++i)
        {
            ret += std::format(", {}", values[i]);
        }
        return ret;
    }

    static math::Vec4 NodeColour(const Kind kind)
    {
        switch (kind)
        {
            case Kind::Entry: return { 0.45f, 0.18f, 0.18f, 1.f };
            case Kind::Output: return { 0.45f, 0.3f, 0.12f, 1.f };
            case Kind::Constant:
            case Kind::Uniform:
            case Kind::Setting:
            case Kind::Matrix: return { 0.2f, 0.38f, 0.22f, 1.f };
            case Kind::TextureCompare:
            case Kind::TextureSample: return { 0.14f, 0.32f, 0.45f, 1.f };
            case Kind::Variable: return { 0.2f, 0.38f, 0.22f, 1.f };
            case Kind::FunctionEntry: return { 0.45f, 0.18f, 0.18f, 1.f };
            case Kind::If:
            case Kind::For:
            case Kind::Return:
            case Kind::Scope: return { 0.45f, 0.3f, 0.12f, 1.f };
            case Kind::Declare:
            case Kind::Assign:
            case Kind::Evaluate: return { 0.14f, 0.32f, 0.45f, 1.f };
            default: return { 0.27f, 0.27f, 0.42f, 1.f };
        }
    }

    void BuildShaderGraphView(const graph::ShaderGraph& shaderGraph, NodeGraphComponent& view, const std::string& function)
    {
        view.nodes.clear();
        std::set<int> shown = {};
        const bool statements = graph::HasStatements(shaderGraph);
        for (const auto& node : shaderGraph.nodes)
        {
            if (node.function != function)
            {
                continue;
            }
            shown.insert(node.id);
            NodeGraphNode item = {};
            item.id = node.id;
            item.title = graph::GetNodeTitle(node);
            if (node.kind == Kind::Variable && std::ranges::contains(shaderGraph.constants, node.name, &graph::ShaderGraphConstant::name))
            {
                item.title = "Global Constant";
            }
            item.colour = NodeColour(node.kind);
            item.position = node.position;
            item.inputs = graph::GetInputPins(node, statements);
            item.outputs = graph::GetOutputPins(node, statements);
            item.deletable = node.kind != Kind::Entry && node.kind != Kind::Output && node.kind != Kind::FunctionEntry;
            switch (node.kind)
            {
                case Kind::Entry:
                case Kind::Output:
                    item.fields.push_back({ "", "Select ports", false });
                    break;
                case Kind::Constant:
                    item.fields.push_back({ "", FormatConstant(node), true });
                    break;
                default:
                    if (node.kind == Kind::Call && std::ranges::any_of(shaderGraph.nodes, [&node](const auto& other)
                        {
                            return other.kind == Kind::FunctionEntry && other.name == node.name;
                        }))
                    {
                        break;
                    }
                    for (const auto& [label, value] : graph::GetNodeFields(node))
                    {
                        const bool menu = label == "type" && (node.kind == Kind::Uniform || node.kind == Kind::Setting ||
                            node.kind == Kind::TextureCompare);
                        item.fields.push_back({ label, value, !menu });
                    }
                    break;
            }
            if (node.kind == Kind::FunctionEntry)
            {
                item.fields.push_back({ "", "Parameters", false });
                item.outputLabels = { "then" };
                item.editableOutput = 1;
                for (const auto& [type, name] : graph::GetParameters(node))
                {
                    item.outputLabels.push_back(type + " " + name);
                }
            }
            view.nodes.push_back(std::move(item));
        }

        view.links.clear();
        for (const auto& link : shaderGraph.links)
        {
            if (!shown.contains(link.fromNode) || !shown.contains(link.toNode))
            {
                continue;
            }
            view.links.push_back({ link.fromNode, link.fromPin, link.toNode, link.toPin });
        }
        view.meshDirty = true;
    }
}
