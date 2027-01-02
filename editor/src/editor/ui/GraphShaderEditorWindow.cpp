#include "GraphShaderEditorWindow.h"

#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "editor/ui/util/ShaderGraphViewUtil.h"
#include "engine/Application.h"
#include "engine/asset/shader/graph/ShaderGraphImporter.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/input/InputComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"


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
        world->AddComponent<NodeGraphComponent>(m_NodeGraph)->font = style::FontPath;
        return m_NodeGraph;
    }

    void GraphShaderEditorWindow::Open(const std::string& text)
    {
        m_Graph = graph::ParseShaderGraph(text).value_or(graph::ShaderGraph{});
        graph::ArrangeLegacyShaderGraph(m_Graph);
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

    std::vector<util::ShaderDeclaration> GraphShaderEditorWindow::GetDeclarations() const
    {
        return util::GetShaderDeclarations(m_Graph);
    }

    void GraphShaderEditorWindow::AddDeclaration(const bool setting)
    {
        Modify([setting](graph::ShaderGraph& shaderGraph)
        {
            util::AddShaderDeclaration(shaderGraph, setting);
        });
    }

    void GraphShaderEditorWindow::SetDeclaration(const bool setting, const std::string& name, const util::DeclarationField field,
                                                 const std::string& value)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            util::SetShaderDeclaration(shaderGraph, setting, name, field, value);
        });
    }

    void GraphShaderEditorWindow::RemoveDeclaration(const bool setting, const std::string& name)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            util::RemoveShaderDeclaration(shaderGraph, setting, name);
        });
    }

    std::vector<util::LocalScope> GraphShaderEditorWindow::GetLocalScopes() const
    {
        const auto* view = Application::Get()->GetWorld()->GetComponent<NodeGraphComponent>(m_NodeGraph);
        return util::GetLocalScopes(m_Graph, m_Function, view ? view->selected : -1);
    }

    void GraphShaderEditorWindow::AddLocal(const int container, const std::string& section)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            util::AddLocalVariable(shaderGraph, m_Function, container, section);
        });
    }

    void GraphShaderEditorWindow::SetLocal(const int local, const util::LocalField field, const std::string& text)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            util::SetLocalVariable(shaderGraph, local, field, text);
        });
    }

    void GraphShaderEditorWindow::RemoveLocal(const int local)
    {
        Modify([local](graph::ShaderGraph& shaderGraph)
        {
            util::RemoveLocalVariable(shaderGraph, local);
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
            for (auto& local : shaderGraph.locals)
            {
                if (local.function == name)
                {
                    local.function = newName;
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
        auto* node = graph::FindShaderGraphNode(shaderGraph, id);
        node->function = m_Function;
        node->parent = m_AddParent;
        node->section = m_AddSection;
        if (m_AddParent != 0)
        {
            node->position = { std::max(0.f, position.x), std::max(0.f, position.y) };
        }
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
                    if (node.function == m_Function && node.parent == 0)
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
                        m_AddParent = event.parent;
                        m_AddSection = event.section;
                        event.node < 0 ? ShowAddMenu(event.position) : ShowNodeMenu(event.node);
                        break;
                    case NodeGraphEventKind::FieldCommitted:
                        CommitField(event.node, event.text);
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
                    case NodeGraphEventKind::LinkSplitRequested:
                        m_AddParent = event.parent;
                        m_AddSection = event.section;
                        SplitLink(event.link, event.position);
                        break;
                    default:
                        break;
                }
            }

            SyncProperties();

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
                    target->parent = node.parent;
                    target->section = node.section;
                    if (!node.sectionPins.empty())
                    {
                        target->width = node.width;
                        target->height = node.sectionHeights.empty() ? 0.f : node.sectionHeights[0];
                        target->elseHeight = node.sectionHeights.size() > 1 ? node.sectionHeights[1] : 0.f;
                    }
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
        util::PruneLocalVariables(m_Graph);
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
            .fontSize = style::FontSize,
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
                const int id = AddNode(shaderGraph, kind, name, position);
                util::UseFirstDeclaration(shaderGraph, id);
                if (kind == Kind::Assign)
                {
                    const auto assignable = graph::GetAssignableVariables(shaderGraph, *graph::FindShaderGraphNode(shaderGraph, id));
                    if (!assignable.empty())
                    {
                        graph::SetAssignedVariable(shaderGraph, id, assignable.front());
                    }
                }
                if (kind == Kind::Variable && name == "value")
                {
                    auto* node = graph::FindShaderGraphNode(shaderGraph, id);
                    const auto visible = graph::GetVisibleVariables(shaderGraph, *node);
                    if (!visible.empty())
                    {
                        node->name = visible.front();
                    }
                }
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
                inputs.emplace_back(std::string("Uniform ") + matrix, add(Kind::Uniform, matrix, { "mat4", "internal" }));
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
            { "Assign", AddNodeOption(Kind::Assign, "=", position) },
            { "If", AddNodeOption(Kind::If, "", position) },
            { "For", add(Kind::For, "i", { "int", "+=", "<" }) },
            { "Return", AddNodeOption(Kind::Return, "", position) },
            { "Scope", AddNodeOption(Kind::Scope, "", position) },
            { "Evaluate", AddNodeOption(Kind::Evaluate, "", position) }
        };

        for (const auto& constant : m_Graph.constants)
        {
            inputs.emplace_back("Constant " + constant.name, AddNodeOption(Kind::Variable, constant.name, position));
        }

        ShowMenu({
            { "Reroute", AddNodeOption(Kind::Reroute, "", position) },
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
        if (node->kind == Kind::Entry || node->kind == Kind::Output || node->kind == Kind::FunctionEntry)
        {
            return;
        }

        ShowMenu({ { "Delete", [this, nodeId]() { DeleteNode(nodeId); } } });
    }

    void GraphShaderEditorWindow::DeleteNode(const int nodeId)
    {
        Modify([nodeId](graph::ShaderGraph& shaderGraph)
        {
            const auto* target = graph::FindShaderGraphNode(shaderGraph, nodeId);
            if (!target)
            {
                return;
            }
            if (target->kind == Kind::Reroute)
            {
                graph::RemoveRerouteNode(shaderGraph, nodeId);
                return;
            }
            std::set<int> removed = { nodeId };
            for (size_t previous = 0; previous != removed.size();)
            {
                previous = removed.size();
                for (const auto& node : shaderGraph.nodes)
                {
                    if (removed.contains(node.parent))
                    {
                        removed.insert(node.id);
                    }
                }
            }
            std::erase_if(shaderGraph.nodes, [&removed](const auto& n) { return removed.contains(n.id); });
            std::erase_if(shaderGraph.links, [&removed](const auto& l) { return removed.contains(l.fromNode) || removed.contains(l.toNode); });
        });
    }

    void GraphShaderEditorWindow::SplitLink(const se::ui::components::NodeGraphLink& link, const math::Vec2& position)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            const auto found = std::ranges::find_if(shaderGraph.links, [&link](const auto& l)
            {
                return l.toNode == link.toNode && l.toPin == link.toPin;
            });
            if (found == shaderGraph.links.end())
            {
                return;
            }
            const int id = AddNode(shaderGraph, Kind::Reroute, "", { position.x - 14.f, position.y - 8.f });
            graph::ShaderGraphLink second = *found;
            found->toNode = id;
            found->toPin = "value";
            second.fromNode = id;
            second.fromPin = "value";
            shaderGraph.links.push_back(second);
        });
    }

    void GraphShaderEditorWindow::CommitField(const int nodeId, const std::string& text)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            auto* node = graph::FindShaderGraphNode(shaderGraph, nodeId);
            if (!node || node->kind != Kind::Constant)
            {
                return;
            }

            util::SetShaderConstantValue(*node, text);
        });
    }

    std::pair<std::string, PropertyList> GraphShaderEditorWindow::GetSelectionProperties(const std::string& currentKey)
    {
        const auto* view = Application::Get()->GetWorld()->GetComponent<NodeGraphComponent>(m_NodeGraph);
        const auto* node = view ? graph::FindShaderGraphNode(m_Graph, view->selected) : nullptr;
        if (!node)
        {
            return { "none", { .title = "No node selected" } };
        }

        auto& properties = (*m_Properties)[node->id];
        const auto values = ReadShaderNode(m_Graph, *node, properties);
        if (values != properties.source)
        {
            ShowShaderNode(properties, values);
        }

        std::string key = std::format("{} {} {} {} {}", static_cast<const void*>(&properties), static_cast<int>(node->kind),
                                      properties.labels.size(), properties.portNames.size(), graph::GetNodeTitle(*node));
        for (const auto& option : properties.variable.options)
        {
            key += " " + option;
        }
        if (key == currentKey)
        {
            return { key, {} };
        }
        return { key, CreateShaderNodePropertyList(graph::GetNodeTitle(*node), properties) };
    }

    void GraphShaderEditorWindow::SyncProperties()
    {
        for (auto& [nodeId, properties] : *m_Properties)
        {
            const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
            if (!node)
            {
                continue;
            }

            const auto values = ReadShaderNode(m_Graph, *node, properties);
            if (values != properties.source)
            {
                ShowShaderNode(properties, values);
                continue;
            }

            const auto edited = EditedShaderNode(properties);
            if (edited == properties.shown)
            {
                continue;
            }
            ApplyProperties(nodeId, properties, edited);
            if (const auto* changed = graph::FindShaderGraphNode(m_Graph, nodeId))
            {
                ShowShaderNode(properties, ReadShaderNode(m_Graph, *changed, properties));
            }
        }
    }

    void GraphShaderEditorWindow::ApplyProperties(const int nodeId, const ShaderNodeProperties& properties, const ShaderNodeValues& values)
    {
        for (size_t i = 0; i < values.fields.size(); ++i)
        {
            if (values.fields[i] == properties.shown.fields[i])
            {
                continue;
            }
            const auto* node = graph::FindShaderGraphNode(m_Graph, nodeId);
            if (node->kind == Kind::FunctionEntry && i == 0)
            {
                RenameFunction(std::string(node->name), values.fields[i]);
                continue;
            }
            const bool assignTarget = node->kind == Kind::Assign && properties.labels[i] == "variable";
            const bool afterTarget = node->kind == Kind::Assign && properties.labels.front() == "variable";
            Modify([&](graph::ShaderGraph& shaderGraph)
            {
                if (assignTarget)
                {
                    graph::SetAssignedVariable(shaderGraph, nodeId, values.fields[i]);
                    return;
                }
                const int field = static_cast<int>(i) - (afterTarget ? 1 : 0);
                auto* target = graph::FindShaderGraphNode(shaderGraph, nodeId);
                const bool named = target->kind == Kind::Uniform || target->kind == Kind::Setting ||
                    target->kind == Kind::TextureSample || target->kind == Kind::TextureCompare;
                if (named && properties.labels[i] == "name")
                {
                    util::SetNodeDeclaration(shaderGraph, nodeId, values.fields[i]);
                    return;
                }
                graph::SetNodeField(*target, field, values.fields[i]);

                const auto& label = properties.labels[i];
                const bool setting = target->kind == Kind::Setting;
                const bool declares = setting || target->kind == Kind::Uniform || target->kind == Kind::TextureSample ||
                    target->kind == Kind::TextureCompare;
                if (declares && (label == "type" || label == "flags" || label == "size"))
                {
                    const auto kind = label == "type" ? util::DeclarationField::Type
                        : label == "flags" ? util::DeclarationField::Flags : util::DeclarationField::Size;
                    util::SetShaderDeclaration(shaderGraph, setting, std::string(target->name), kind, values.fields[i]);
                }
            });
        }
        if (values.parameters != properties.shown.parameters)
        {
            SetParameters(nodeId, values.parameters);
        }
        for (size_t i = 0; i < values.ports.size(); ++i)
        {
            if (values.ports[i] != properties.shown.ports[i])
            {
                SetPort(nodeId, properties.portNames[i], values.ports[i]);
            }
        }
    }

    void GraphShaderEditorWindow::SetPort(const int nodeId, const std::string& port, const bool enabled)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            auto* node = graph::FindShaderGraphNode(shaderGraph, nodeId);
            if (!node)
            {
                return;
            }
            const bool isEntry = node->kind == Kind::Entry;
            if (enabled)
            {
                node->ports.push_back(port);
                return;
            }
            std::erase(node->ports, port);
            std::erase_if(shaderGraph.links, [&](const auto& l)
            {
                return isEntry ? l.fromNode == nodeId && l.fromPin == port : l.toNode == nodeId && l.toPin == port;
            });
        });
    }

    void GraphShaderEditorWindow::SetParameters(const int nodeId, std::vector<std::pair<std::string, std::string>> parameters)
    {
        Modify([&](graph::ShaderGraph& shaderGraph)
        {
            auto* entry = graph::FindShaderGraphNode(shaderGraph, nodeId);
            if (!entry)
            {
                return;
            }

            const auto before = graph::GetParameters(*entry);
            const bool sameSize = before.size() == parameters.size();
            std::vector<int> previous(parameters.size(), -1);
            std::set<std::string> names = { "", "then" };
            for (size_t i = 0; i < parameters.size(); ++i)
            {
                auto& name = parameters[i].second;
                if (sameSize)
                {
                    previous[i] = static_cast<int>(i);
                }
                else if (const auto it = std::ranges::find(before, name, &graph::ShaderParameter::name); it != before.end())
                {
                    previous[i] = static_cast<int>(it - before.begin());
                }

                const bool identifier = !name.empty() && !std::isdigit(static_cast<unsigned char>(name.front())) &&
                    std::ranges::all_of(name, [](const unsigned char c) { return std::isalnum(c) || c == '_'; });
                if (!identifier || names.contains(name))
                {
                    name = previous[i] >= 0 ? before[previous[i]].name : "param";
                    for (int suffix = 1; names.contains(name); ++suffix)
                    {
                        name = std::format("param_{}", suffix);
                    }
                }
                names.insert(name);
            }

            const auto renamed = [&](const int index) -> std::string
            {
                const auto it = std::ranges::find(previous, index);
                return it == previous.end() ? std::string{} : parameters[it - previous.begin()].second;
            };
            std::map<std::pair<int, std::string>, std::string> outputs = {};
            std::map<std::pair<int, std::string>, std::string> inputs = {};
            for (int i = 0; i < static_cast<int>(before.size()); ++i)
            {
                outputs[{ nodeId, before[i].name }] = renamed(i);
            }

            entry->ports.resize(1);
            for (const auto& [type, name] : parameters)
            {
                entry->ports.push_back(type + " " + name);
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
                        node.ports.push_back(parameter.second);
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
}
