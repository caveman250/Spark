#include "GraphShaderEditorWindow.h"

#include "editor/Editor.h"
#include "editor/ui/util/ShaderGraphViewUtil.h"
#include "engine/Application.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/input/InputComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"

#include <numeric>
#include <sstream>

namespace se::editor::ui
{
    namespace graph = asset::shader::graph;
    using Kind = graph::ShaderGraphNodeKind;
    using se::ui::components::NodeGraphComponent;
    using se::ui::components::NodeGraphEventKind;
    using se::ui::components::NodeGraphNode;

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
        m_Text.reset();
        m_UndoStack.clear();
        m_RedoStack.clear();
        m_Function.clear();
        m_ViewDirty = true;
    }

    std::optional<std::string> GraphShaderEditorWindow::GetText() const
    {
        if (!m_Text)
        {
            m_Text = graph::SerialiseShaderGraph(m_Graph);
        }
        return m_Text;
    }

    void GraphShaderEditorWindow::AddConstant()
    {
        Modify([](graph::ShaderGraph& shaderGraph)
        {
            std::string name = "CONSTANT";
            for (int i = 1; std::ranges::contains(shaderGraph.constants, name, &graph::ShaderGraphConstant::name); ++i)
            {
                name = std::format("CONSTANT_{}", i);
            }
            graph::ShaderGraphConstant constant = {};
            constant.type = "float";
            constant.name = name;
            constant.value = "1.0";
            shaderGraph.constants.push_back(std::move(constant));
        });
    }

    void GraphShaderEditorWindow::SetConstant(const size_t index, const graph::ShaderGraphConstant& constant)
    {
        Modify([index, &constant](graph::ShaderGraph& shaderGraph)
        {
            if (index >= shaderGraph.constants.size())
            {
                return;
            }
            const std::string previous = shaderGraph.constants[index].name;
            const bool taken = constant.name != previous &&
                std::ranges::contains(shaderGraph.constants, constant.name, &graph::ShaderGraphConstant::name);
            if (constant.name.empty() || taken)
            {
                return;
            }
            shaderGraph.constants[index] = constant;
            for (auto& node : shaderGraph.nodes)
            {
                if (node.kind == Kind::Variable && node.name == previous)
                {
                    node.name = constant.name;
                }
            }
        });
    }

    void GraphShaderEditorWindow::RemoveConstant(const size_t index)
    {
        Modify([index](graph::ShaderGraph& shaderGraph)
        {
            if (index < shaderGraph.constants.size())
            {
                shaderGraph.constants.erase(shaderGraph.constants.begin() + static_cast<std::ptrdiff_t>(index));
            }
        });
    }

    std::vector<std::string> GraphShaderEditorWindow::GetFunctionNames() const
    {
        std::vector<std::string> names = {};
        for (const auto& node : m_Graph.nodes)
        {
            if (node.kind == Kind::FunctionEntry)
            {
                names.push_back(node.name);
            }
        }
        return names;
    }

    void GraphShaderEditorWindow::OpenFunction(const std::string& name)
    {
        m_Function = name;
    }

    void GraphShaderEditorWindow::AddFunction()
    {
        const auto names = GetFunctionNames();
        std::string name = "NewFunction";
        for (int i = 1; std::ranges::contains(names, name); ++i)
        {
            name = std::format("NewFunction_{}", i);
        }
        Modify([&name](graph::ShaderGraph& shaderGraph)
        {
            const int id = graph::AddShaderGraphNode(shaderGraph, Kind::FunctionEntry, name, { 20.f, 30.f });
            auto* node = graph::FindShaderGraphNode(shaderGraph, id);
            node->ports = { "void" };
            node->function = name;
        });
        OpenFunction(name);
    }

    void GraphShaderEditorWindow::RenameFunction(const std::string& name, const std::string& newName)
    {
        const bool identifier = !newName.empty() && !std::isdigit(static_cast<unsigned char>(newName.front())) &&
            std::ranges::all_of(newName, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
        if (name.empty() || !identifier || newName == "main" || std::ranges::contains(GetFunctionNames(), newName))
        {
            return;
        }
        const bool active = m_Function == name;
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            for (auto& node : shaderGraph.nodes)
            {
                if (node.function == name)
                {
                    node.function = newName;
                }
                if ((node.kind == Kind::FunctionEntry || node.kind == Kind::Call) && node.name == name)
                {
                    node.name = newName;
                }
            }
        });
        if (active)
        {
            m_Function = newName;
        }
    }

    void GraphShaderEditorWindow::RemoveFunction(const std::string& name)
    {
        if (name.empty())
        {
            return;
        }
        Modify([&name](graph::ShaderGraph& shaderGraph)
        {
            std::set<int> removed = {};
            for (const auto& node : shaderGraph.nodes)
            {
                if (node.function == name)
                {
                    removed.insert(node.id);
                }
            }
            std::erase_if(shaderGraph.nodes, [&removed](const auto& node) { return removed.contains(node.id); });
            std::erase_if(shaderGraph.links, [&removed](const auto& link)
            {
                return removed.contains(link.fromNode) || removed.contains(link.toNode);
            });
        });
    }

    int GraphShaderEditorWindow::AddNode(graph::ShaderGraph& shaderGraph, const Kind kind, const std::string& name,
                                         const math::Vec2& position) const
    {
        const int id = graph::AddShaderGraphNode(shaderGraph, kind, name, position);
        graph::FindShaderGraphNode(shaderGraph, id)->function = m_Function;
        return id;
    }

    void GraphShaderEditorWindow::Update()
    {
        auto world = Application::Get()->GetWorld();
        if (auto* view = world->GetComponent<NodeGraphComponent>(m_NodeGraph))
        {
            if (!m_Function.empty() && !std::ranges::contains(GetFunctionNames(), m_Function))
            {
                m_Function.clear();
                m_ViewDirty = true;
            }
            if (m_Function != m_ViewFunction)
            {
                view->events.clear();
                math::Vec2 corner = {};
                bool first = true;
                for (const auto& node : m_Graph.nodes)
                {
                    if (node.function == m_Function)
                    {
                        corner.x = first ? node.position.x : std::min(corner.x, node.position.x);
                        corner.y = first ? node.position.y : std::min(corner.y, node.position.y);
                        first = false;
                    }
                }
                const float scale = Application::Get()->GetWindow()->GetContentScale();
                view->pan = { (20.f - corner.x) * scale, (30.f - corner.y) * scale };
                view->zoom = 1.f;
                view->selected = -1;
                view->editNode = -1;
                view->editField = -1;
                m_ViewFunction = m_Function;
                m_ViewDirty = true;
                util::BuildShaderGraphView(m_Graph, *view, m_Function);
            }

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
                        event.pin.empty() ? CommitField(event.node, event.field, event.text)
                                          : EditParameter(event.node, event.pin, event.text);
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
                util::BuildShaderGraphView(m_Graph, *view, m_Function);
                m_ViewDirty = false;
            }
        }

        ShaderDocumentWindow::Update();
    }

    void GraphShaderEditorWindow::ApplyView(const NodeGraphComponent& view)
    {
        Modify([this, &view](graph::ShaderGraph& shaderGraph)
        {
            std::set<int> active = {};
            for (const auto& node : shaderGraph.nodes)
            {
                if (node.function == m_ViewFunction)
                {
                    active.insert(node.id);
                }
            }
            std::erase_if(shaderGraph.links, [&active](const auto& link)
            {
                return active.contains(link.fromNode) && active.contains(link.toNode);
            });
            std::erase_if(shaderGraph.nodes, [this, &view](const graph::ShaderGraphNode& node)
            {
                return node.function == m_ViewFunction && node.kind != Kind::FunctionEntry &&
                    std::ranges::find(view.nodes, node.id, &NodeGraphNode::id) == view.nodes.end();
            });
            for (const auto& node : view.nodes)
            {
                if (auto* target = graph::FindShaderGraphNode(shaderGraph, node.id))
                {
                    target->position = node.position;
                }
            }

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
        const auto before = *GetText();
        change(m_Graph);
        m_Text.reset();
        if (before != *GetText())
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
        m_Text.reset();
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
        m_Text.reset();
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
                AddNode(shaderGraph, kind, name, position);
            });
        };
    }

    void GraphShaderEditorWindow::ShowAddMenu(const math::Vec2& position)
    {
        const auto submenu = [this](Menu options)
        {
            return [this, options]() { ShowMenu(options); };
        };
        const auto add = [this, position](const Kind kind, const std::string& name, const std::vector<std::string>& ports)
        {
            return std::function<void()>([this, position, kind, name, ports]()
            {
                Modify([&](graph::ShaderGraph& shaderGraph)
                {
                    const int id = AddNode(shaderGraph, kind, name, position);
                    graph::FindShaderGraphNode(shaderGraph, id)->ports = ports;
                });
            });
        };

        Menu inputs = {
            { "Constant int", AddNodeOption(Kind::Constant, "int", position) },
            { "Constant float", AddNodeOption(Kind::Constant, "float", position) },
            { "Constant vec2", AddNodeOption(Kind::Constant, "vec2", position) },
            { "Constant vec3", AddNodeOption(Kind::Constant, "vec3", position) },
            { "Constant vec4", AddNodeOption(Kind::Constant, "vec4", position) },
            { "Uniform", AddNodeOption(Kind::Uniform, "Param", position) },
            { "Setting", AddNodeOption(Kind::Setting, "Setting", position) },
            { "Texture Sample", AddNodeOption(Kind::TextureSample, "Texture", position) },
            { "Texture Compare", AddNodeOption(Kind::TextureCompare, "ShadowMap", position) },
            { "Variable", AddNodeOption(Kind::Variable, "value", position) }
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
        for (const auto* op : { "<", "<=", ">", ">=", "==", "&&", "||" })
        {
            math.emplace_back(op, AddNodeOption(Kind::Operator, op, position));
        }

        Menu functions = {};
        for (const auto& function : graph::GetFunctionDefs())
        {
            functions.emplace_back(function.name, AddNodeOption(Kind::Function, function.name, position));
        }
        for (const auto& node : m_Graph.nodes)
        {
            if (node.kind != Kind::FunctionEntry || node.name == m_Function)
            {
                continue;
            }
            std::vector<std::string> arguments = {};
            for (const auto& parameter : graph::GetParameters(node))
            {
                arguments.push_back(parameter.name);
            }
            functions.emplace_back("Call " + node.name, add(Kind::Call, node.name, arguments));
        }

        Menu vectors = {
            { "Split", AddNodeOption(Kind::Split, "", position) },
            { "Make vec2", AddNodeOption(Kind::Combine, "vec2", position) },
            { "Make vec3", AddNodeOption(Kind::Combine, "vec3", position) },
            { "Make vec4", AddNodeOption(Kind::Combine, "vec4", position) },
            { "Member", AddNodeOption(Kind::Member, "xyz", position) },
            { "Index", AddNodeOption(Kind::Index, "", position) },
            { "Call", add(Kind::Call, "vec4", { "a0", "a1" }) }
        };

        const Menu statements = {
            { "Local Variable", add(Kind::Declare, "value", { "float", "" }) },
            { "Assign", AddNodeOption(Kind::Assign, "=", position) },
            { "If", AddNodeOption(Kind::If, "", position) },
            { "For", add(Kind::For, "i", { "int", "+=" }) },
            { "Return", AddNodeOption(Kind::Return, "", position) },
            { "Scope", AddNodeOption(Kind::Scope, "", position) },
            { "Evaluate", AddNodeOption(Kind::Evaluate, "", position) }
        };

        for (const auto& constant : m_Graph.constants)
        {
            inputs.emplace_back("Constant " + constant.name, AddNodeOption(Kind::Variable, constant.name, position));
        }

        ShowMenu({
            { "Inputs...", submenu(inputs) },
            { "Math...", submenu(math) },
            { "Functions...", submenu(functions) },
            { "Vectors...", submenu(vectors) },
            { "Statements...", submenu(statements) }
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

        if (node->kind == Kind::FunctionEntry)
        {
            ShowParameterMenu(nodeId);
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
        std::vector<std::string> names = {};
        for (const auto& def : defs)
        {
            names.push_back(def.name);
        }
        for (const auto& port : node->ports)
        {
            if (!std::ranges::contains(names, port))
            {
                names.push_back(port);
            }
        }

        Menu options = {};
        for (const auto& name : names)
        {
            const bool selected = std::ranges::contains(node->ports, name);
            options.emplace_back((selected ? "[x] " : "[  ] ") + name, [this, nodeId, isEntry, port = name]()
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

    void GraphShaderEditorWindow::ShowParameterMenu(const int nodeId)
    {
        const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
        if (!node)
        {
            return;
        }

        Menu options = {};
        for (const auto* type : { "int", "float", "vec2", "vec3", "vec4", "mat3", "mat4" })
        {
            options.emplace_back(std::string("Add ") + type, [this, nodeId, type = std::string(type)]()
            {
                AddParameter(nodeId, type);
            });
        }
        for (const auto& parameter : graph::GetParameters(*node))
        {
            options.emplace_back("Remove " + parameter.name, [this, nodeId, name = parameter.name]()
            {
                EditParameter(nodeId, name, "");
            });
        }
        ShowMenu(std::move(options));
    }

    void GraphShaderEditorWindow::AddParameter(const int nodeId, const std::string& type)
    {
        const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
        if (!node)
        {
            return;
        }

        auto parameters = graph::GetParameters(*node);
        std::vector<int> previous(parameters.size());
        std::iota(previous.begin(), previous.end(), 0);
        std::string name = "param";
        for (int i = 1; std::ranges::contains(parameters, name, &graph::ShaderParameter::name); ++i)
        {
            name = std::format("param_{}", i);
        }
        parameters.push_back({ type, name });
        previous.push_back(-1);
        SetParameters(nodeId, parameters, previous);
    }

    void GraphShaderEditorWindow::EditParameter(const int nodeId, const std::string& name, const std::string& declaration)
    {
        m_ViewDirty = true;
        const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
        if (!node)
        {
            return;
        }

        auto parameters = graph::GetParameters(*node);
        const auto found = std::ranges::find(parameters, name, &graph::ShaderParameter::name);
        if (found == parameters.end())
        {
            return;
        }
        const auto index = static_cast<int>(found - parameters.begin());
        std::vector<int> previous(parameters.size());
        std::iota(previous.begin(), previous.end(), 0);

        std::istringstream stream(declaration);
        std::vector<std::string> words(std::istream_iterator<std::string>(stream), {});
        if (words.empty())
        {
            parameters.erase(found);
            previous.erase(previous.begin() + index);
        }
        else
        {
            const auto newName = words.back();
            words.pop_back();
            const bool identifier = !std::isdigit(static_cast<unsigned char>(newName.front())) &&
                std::ranges::all_of(newName, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
            if (!identifier || newName == "then" || (newName != name && std::ranges::contains(parameters, newName, &graph::ShaderParameter::name)))
            {
                return;
            }
            found->name = newName;
            if (!words.empty())
            {
                found->type = words.front();
                for (size_t i = 1; i < words.size(); ++i)
                {
                    found->type += " " + words[i];
                }
            }
        }
        SetParameters(nodeId, parameters, previous);
    }

    void GraphShaderEditorWindow::SetParameters(const int nodeId, const std::vector<graph::ShaderParameter>& parameters,
                                                const std::vector<int>& previous)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            auto* entry = graph::FindShaderGraphNode(shaderGraph, nodeId);
            if (!entry)
            {
                return;
            }

            const auto before = graph::GetParameters(*entry);
            const auto renamed = [&](const int index) -> std::string
            {
                const auto it = std::ranges::find(previous, index);
                return it == previous.end() ? std::string{} : parameters[it - previous.begin()].name;
            };
            std::map<std::pair<int, std::string>, std::string> outputs = {};
            std::map<std::pair<int, std::string>, std::string> inputs = {};
            for (int i = 0; i < static_cast<int>(before.size()); ++i)
            {
                outputs[{ nodeId, before[i].name }] = renamed(i);
            }

            entry->ports.resize(1);
            for (const auto& parameter : parameters)
            {
                entry->ports.push_back(parameter.type + " " + parameter.name);
            }

            for (auto& node : shaderGraph.nodes)
            {
                if (node.kind == Kind::Call && node.name == entry->name)
                {
                    for (int i = 0; i < static_cast<int>(node.ports.size()); ++i)
                    {
                        inputs[{ node.id, node.ports[i] }] = renamed(i);
                    }
                    node.ports.clear();
                    for (const auto& parameter : parameters)
                    {
                        node.ports.push_back(parameter.name);
                    }
                }
            }

            std::vector<graph::ShaderGraphLink> links = {};
            for (auto& link : shaderGraph.links)
            {
                if (const auto it = outputs.find({ link.fromNode, link.fromPin }); it != outputs.end())
                {
                    link.fromPin = it->second;
                }
                if (const auto it = inputs.find({ link.toNode, link.toPin }); it != inputs.end())
                {
                    link.toPin = it->second;
                }
                if (!link.fromPin.empty() && !link.toPin.empty())
                {
                    links.push_back(link);
                }
            }
            shaderGraph.links = std::move(links);
        });
    }

    void GraphShaderEditorWindow::PressField(const int nodeId, const int)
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
        if (node->kind == Kind::FunctionEntry)
        {
            ShowParameterMenu(nodeId);
            return;
        }

        const auto types = node->kind == Kind::TextureCompare
            ? std::vector<std::string>{ "sampler2DDepth", "samplerCubeDepth" }
            : std::vector<std::string>{ "int", "float", "vec2", "vec3", "vec4", "mat4" };

        Menu options = {};
        for (const auto& type : types)
        {
            options.emplace_back(type, [this, nodeId, type]()
            {
                Modify([&](graph::ShaderGraph& shaderGraph)
                {
                    if (auto* target = graph::FindShaderGraphNode(shaderGraph, nodeId))
                    {
                        target->ports.resize(std::max<size_t>(target->ports.size(), 1));
                        target->ports.front() = type;
                    }
                });
            });
        }
        ShowMenu(std::move(options));
    }

    void GraphShaderEditorWindow::CommitField(const int nodeId, const int field, const std::string& text)
    {
        if (const auto* entry = graph::FindShaderGraphNode(m_Graph, nodeId); entry && entry->kind == Kind::FunctionEntry && field == 0)
        {
            RenameFunction(std::string(entry->name), text);
            m_ViewDirty = true;
            return;
        }

        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            auto* node = graph::FindShaderGraphNode(shaderGraph, nodeId);
            if (!node)
            {
                return;
            }
            if (node->kind != Kind::Constant)
            {
                graph::SetNodeField(*node, field, text);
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
