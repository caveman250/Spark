#include "GraphShaderEditorWindow.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/input/InputComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"

#include <sstream>

namespace se::editor::ui
{
    namespace graph = asset::shader::graph;
    using Kind = graph::ShaderGraphNodeKind;
    using se::ui::components::NodeGraphComponent;
    using se::ui::components::NodeGraphEventKind;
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
            case Kind::Matrix: return { 0.2f, 0.38f, 0.22f, 1.f };
            case Kind::TextureSample: return { 0.14f, 0.32f, 0.45f, 1.f };
            default: return { 0.27f, 0.27f, 0.42f, 1.f };
        }
    }

    ecs::Id GraphShaderEditorWindow::CreateContent()
    {
        auto world = Application::Get()->GetWorld();
        m_NodeGraph = world->CreateEntity(m_Editor->GetEditorScene(), "Node Graph");
        world->AddComponent<se::ui::components::WidgetComponent>(m_NodeGraph);
        auto* transform = world->AddComponent<se::ui::components::RectTransformComponent>(m_NodeGraph);
        transform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        transform->maxY = StatusHeight;
        auto* mouse = world->AddComponent<se::ui::components::MouseInputComponent>(m_NodeGraph);
        mouse->receivesScrollEvents = true;
        world->AddComponent<se::ui::components::KeyInputComponent>(m_NodeGraph)->keyMask = input::Key::Unknown;
        world->AddComponent<NodeGraphComponent>(m_NodeGraph)->font = "/engine_assets/fonts/CascadiaCode.sass";
        return m_NodeGraph;
    }

    void GraphShaderEditorWindow::Open(const std::string& text)
    {
        m_Graph = graph::ParseShaderGraph(text).value_or(graph::ShaderGraph{});
        m_UndoStack.clear();
        m_RedoStack.clear();
        m_ViewDirty = true;
    }

    std::optional<std::string> GraphShaderEditorWindow::GetText() const
    {
        return graph::SerialiseShaderGraph(m_Graph);
    }

    void GraphShaderEditorWindow::Update()
    {
        auto world = Application::Get()->GetWorld();
        if (auto* view = world->GetComponent<NodeGraphComponent>(m_NodeGraph))
        {
            const auto events = std::move(view->events);
            view->events.clear();
            for (const auto& event : events)
            {
                switch (event.kind)
                {
                    case NodeGraphEventKind::Changed:
                        ApplyView(*view);
                        break;
                    case NodeGraphEventKind::ContextRequested:
                        event.node < 0 ? ShowAddMenu(event.position) : ShowNodeMenu(event.node);
                        break;
                    case NodeGraphEventKind::FieldPressed:
                        PressField(event.node, event.field);
                        break;
                    case NodeGraphEventKind::FieldCommitted:
                        CommitField(event.node, event.field, event.text);
                        break;
                    case NodeGraphEventKind::Save:
                        m_OnSave();
                        break;
                    case NodeGraphEventKind::Undo:
                        Undo();
                        break;
                    case NodeGraphEventKind::Redo:
                        Redo();
                        break;
                }
            }

            if (m_ViewDirty)
            {
                SyncView(*view);
                m_ViewDirty = false;
            }
        }

        ShaderDocumentWindow::Update();
    }

    void GraphShaderEditorWindow::SyncView(NodeGraphComponent& view) const
    {
        view.nodes.clear();
        for (const auto& node : m_Graph.nodes)
        {
            NodeGraphNode item = {};
            item.id = node.id;
            item.title = graph::GetNodeTitle(node);
            item.colour = NodeColour(node.kind);
            item.position = node.position;
            item.inputs = graph::GetInputPins(node);
            item.outputs = graph::GetOutputPins(node);
            item.deletable = node.kind != Kind::Entry && node.kind != Kind::Output;
            switch (node.kind)
            {
                case Kind::Entry:
                case Kind::Output:
                    item.fields.push_back({ "", "Select ports", false });
                    break;
                case Kind::Constant:
                    item.fields.push_back({ "", FormatConstant(node), true });
                    break;
                case Kind::Uniform:
                    item.fields.push_back({ "name", node.name, true });
                    item.fields.push_back({ "type", node.ports.empty() ? "float" : node.ports.front(), false });
                    break;
                case Kind::TextureSample:
                    item.fields.push_back({ "name", node.name, true });
                    break;
                default:
                    break;
            }
            view.nodes.push_back(std::move(item));
        }

        view.links.clear();
        for (const auto& link : m_Graph.links)
        {
            view.links.push_back({ link.fromNode, link.fromPin, link.toNode, link.toPin });
        }
        view.meshDirty = true;
    }

    void GraphShaderEditorWindow::ApplyView(const NodeGraphComponent& view)
    {
        Modify([&view](graph::ShaderGraph& shaderGraph)
        {
            std::erase_if(shaderGraph.nodes, [&view](const graph::ShaderGraphNode& node)
            {
                return std::ranges::find(view.nodes, node.id, &NodeGraphNode::id) == view.nodes.end();
            });
            for (const auto& node : view.nodes)
            {
                if (auto* target = graph::FindShaderGraphNode(shaderGraph, node.id))
                {
                    target->position = node.position;
                }
            }

            shaderGraph.links.clear();
            for (const auto& link : view.links)
            {
                graph::ShaderGraphLink item = {};
                item.fromNode = link.fromNode;
                item.fromPin = link.fromPin;
                item.toNode = link.toNode;
                item.toPin = link.toPin;
                shaderGraph.links.push_back(item);
            }
        });
    }

    void GraphShaderEditorWindow::Modify(const std::function<void(graph::ShaderGraph&)>& change)
    {
        const auto before = graph::SerialiseShaderGraph(m_Graph);
        change(m_Graph);
        if (before != graph::SerialiseShaderGraph(m_Graph))
        {
            m_UndoStack.push_back(before);
            m_RedoStack.clear();
        }
        m_ViewDirty = true;
    }

    void GraphShaderEditorWindow::Undo()
    {
        if (m_UndoStack.empty())
        {
            return;
        }
        m_RedoStack.push_back(graph::SerialiseShaderGraph(m_Graph));
        m_Graph = graph::ParseShaderGraph(m_UndoStack.back()).value_or(m_Graph);
        m_UndoStack.pop_back();
        m_ViewDirty = true;
    }

    void GraphShaderEditorWindow::Redo()
    {
        if (m_RedoStack.empty())
        {
            return;
        }
        m_UndoStack.push_back(graph::SerialiseShaderGraph(m_Graph));
        m_Graph = graph::ParseShaderGraph(m_RedoStack.back()).value_or(m_Graph);
        m_RedoStack.pop_back();
        m_ViewDirty = true;
    }

    void GraphShaderEditorWindow::ShowMenu(Menu options)
    {
        const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
        se::ui::util::ContextMenuParams params = {
            .fontSize = 14,
            .mousePos = { input->mouseX, input->mouseY },
            .scene = m_Editor->GetEditorScene()
        };
        for (auto& [name, callback] : options)
        {
            params.AddOption(name, [alive = std::weak_ptr(m_Alive), callback]()
            {
                if (!alive.expired())
                {
                    callback();
                }
            });
        }
        se::ui::util::CreateContextMenu(params);
    }

    std::function<void()> GraphShaderEditorWindow::AddNodeOption(const Kind kind, const std::string& name, const math::Vec2& position)
    {
        return [this, kind, name, position]()
        {
            Modify([&](graph::ShaderGraph& shaderGraph)
            {
                graph::AddShaderGraphNode(shaderGraph, kind, name, position);
            });
        };
    }

    void GraphShaderEditorWindow::ShowAddMenu(const math::Vec2& position)
    {
        const auto submenu = [this](Menu options)
        {
            return [this, options]() { ShowMenu(options); };
        };

        Menu inputs = {
            { "Constant float", AddNodeOption(Kind::Constant, "float", position) },
            { "Constant vec2", AddNodeOption(Kind::Constant, "vec2", position) },
            { "Constant vec3", AddNodeOption(Kind::Constant, "vec3", position) },
            { "Constant vec4", AddNodeOption(Kind::Constant, "vec4", position) },
            { "Uniform", AddNodeOption(Kind::Uniform, "Param", position) },
            { "Texture Sample", AddNodeOption(Kind::TextureSample, "Texture", position) }
        };
        if (m_Graph.stage == asset::ShaderType::Vertex)
        {
            for (const auto* matrix : { "model", "view", "proj", "inverseModel" })
            {
                inputs.emplace_back(std::string("Matrix ") + matrix, AddNodeOption(Kind::Matrix, matrix, position));
            }
        }

        Menu math = {
            { "Add", AddNodeOption(Kind::Operator, "+", position) },
            { "Subtract", AddNodeOption(Kind::Operator, "-", position) },
            { "Multiply", AddNodeOption(Kind::Operator, "*", position) },
            { "Divide", AddNodeOption(Kind::Operator, "/", position) }
        };

        Menu functions = {};
        for (const auto& function : graph::GetFunctionDefs())
        {
            functions.emplace_back(function.name, AddNodeOption(Kind::Function, function.name, position));
        }

        Menu vectors = {
            { "Split", AddNodeOption(Kind::Split, "", position) },
            { "Make vec2", AddNodeOption(Kind::Combine, "vec2", position) },
            { "Make vec3", AddNodeOption(Kind::Combine, "vec3", position) },
            { "Make vec4", AddNodeOption(Kind::Combine, "vec4", position) }
        };

        ShowMenu({
            { "Inputs...", submenu(inputs) },
            { "Math...", submenu(math) },
            { "Functions...", submenu(functions) },
            { "Vectors...", submenu(vectors) }
        });
    }

    void GraphShaderEditorWindow::ShowNodeMenu(const int nodeId)
    {
        const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
        if (!node)
        {
            return;
        }
        if (node->kind == Kind::Entry || node->kind == Kind::Output)
        {
            ShowPortMenu(nodeId);
            return;
        }

        ShowMenu({ { "Delete", [this, nodeId]()
        {
            Modify([nodeId](graph::ShaderGraph& shaderGraph)
            {
                std::erase_if(shaderGraph.nodes, [nodeId](const auto& n) { return n.id == nodeId; });
                std::erase_if(shaderGraph.links, [nodeId](const auto& l) { return l.fromNode == nodeId || l.toNode == nodeId; });
            });
        } } });
    }

    void GraphShaderEditorWindow::ShowPortMenu(const int nodeId)
    {
        const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
        if (!node)
        {
            return;
        }

        const bool isEntry = node->kind == Kind::Entry;
        const auto& defs = isEntry ? graph::GetInputPortDefs(m_Graph.stage) : graph::GetOutputPortDefs(m_Graph.stage);
        Menu options = {};
        for (const auto& def : defs)
        {
            const bool selected = std::ranges::contains(node->ports, def.name);
            options.emplace_back((selected ? "[x] " : "[  ] ") + def.name, [this, nodeId, isEntry, port = def.name]()
            {
                Modify([&](graph::ShaderGraph& shaderGraph)
                {
                    auto* target = graph::FindShaderGraphNode(shaderGraph, nodeId);
                    if (!target)
                    {
                        return;
                    }
                    if (std::erase(target->ports, port) == 0)
                    {
                        target->ports.push_back(port);
                        return;
                    }
                    std::erase_if(shaderGraph.links, [&](const auto& l)
                    {
                        return isEntry ? l.fromNode == nodeId && l.fromPin == port : l.toNode == nodeId && l.toPin == port;
                    });
                });
            });
        }
        ShowMenu(std::move(options));
    }

    void GraphShaderEditorWindow::PressField(const int nodeId, const int)
    {
        const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
        if (!node)
        {
            return;
        }
        if (node->kind != Kind::Uniform)
        {
            ShowPortMenu(nodeId);
            return;
        }

        Menu options = {};
        for (const auto* type : { "float", "vec2", "vec3", "vec4" })
        {
            options.emplace_back(type, [this, nodeId, type = std::string(type)]()
            {
                Modify([&](graph::ShaderGraph& shaderGraph)
                {
                    if (auto* target = graph::FindShaderGraphNode(shaderGraph, nodeId))
                    {
                        target->ports = { type };
                    }
                });
            });
        }
        ShowMenu(std::move(options));
    }

    void GraphShaderEditorWindow::CommitField(const int nodeId, const int, const std::string& text)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            auto* node = graph::FindShaderGraphNode(shaderGraph, nodeId);
            if (!node)
            {
                return;
            }
            if (node->kind != Kind::Constant)
            {
                node->name = text;
                return;
            }

            std::string spaced = text;
            std::ranges::replace(spaced, ',', ' ');
            std::istringstream stream(spaced);
            float values[] = { node->value.x, node->value.y, node->value.z, node->value.w };
            float value = 0.f;
            for (int i = 0; i < 4 && stream >> value; ++i)
            {
                values[i] = value;
            }
            node->value = { values[0], values[1], values[2], values[3] };
        });
    }
}
