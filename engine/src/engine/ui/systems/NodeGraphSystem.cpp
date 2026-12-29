#include "NodeGraphSystem.h"

#include "UIKeyboardInputSystem.h"
#include "UIMouseInputSystem.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "engine/profiling/Profiler.h"
#include "engine/time/TimeUtil.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/NodeGraphComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/NodeGraphLayout.h"

namespace se::ui::systems
{
    using components::NodeGraphComponent;
    using components::NodeGraphDrag;
    using components::NodeGraphEventKind;
    using components::NodeGraphLink;
    using components::NodeGraphNode;
    using util::NodeGraphMetrics;

    struct NodeGraphHit
    {
        int node = -1;
        int field = -1;
        std::string pin = {};
        bool output = false;
    };

    static NodeGraphHit HitTest(const NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        const float pinRadius = 9.f * metrics.unit;
        const auto mouse = graph.mouse;
        for (auto node = graph.nodes.rbegin(); node != graph.nodes.rend(); ++node)
        {
            if (node->reroute)
            {
                const auto centre = util::GetNodeGraphPinPosition(graph, metrics, *node, 0, false);
                const float dx = mouse.x - centre.x;
                if (std::abs(dx) > 14.f * metrics.unit || std::abs(mouse.y - centre.y) > 10.f * metrics.unit)
                {
                    continue;
                }
                if (std::abs(dx) <= 6.f * metrics.unit)
                {
                    return { node->id };
                }
                const bool output = dx > 0.f;
                return { node->id, -1, output ? node->outputs.front() : node->inputs.front(), output };
            }

            for (const bool output : { false, true })
            {
                const auto& pins = output ? node->outputs : node->inputs;
                for (int i = 0; i < static_cast<int>(pins.size()); ++i)
                {
                    const auto pin = util::GetNodeGraphPinPosition(graph, metrics, *node, i, output);
                    if (std::abs(mouse.x - pin.x) <= pinRadius && std::abs(mouse.y - pin.y) <= pinRadius)
                    {
                        return { node->id, -1, pins[i], output };
                    }
                }
            }

            const auto position = util::GetNodeGraphNodePosition(graph, metrics, *node);
            const auto size = util::GetNodeGraphNodeSize(metrics, *node);
            if (mouse.x >= position.x && mouse.x < position.x + size.x && mouse.y >= position.y && mouse.y < position.y + size.y)
            {
                const float row = (mouse.y - position.y - metrics.headerHeight) / metrics.rowHeight;
                const int field = row >= 0.f && row < static_cast<float>(node->fields.size()) ? static_cast<int>(row) : -1;
                return { node->id, field };
            }
        }
        return {};
    }

    static std::optional<NodeGraphLink> HitTestLink(const NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        constexpr int segments = 48;
        const auto pinPosition = [&](const int id, const std::string& pin, const bool output) -> std::optional<math::Vec2>
        {
            const auto node = std::ranges::find(graph.nodes, id, &NodeGraphNode::id);
            if (node == graph.nodes.end())
            {
                return std::nullopt;
            }
            const auto& pins = output ? node->outputs : node->inputs;
            const auto it = std::ranges::find(pins, pin);
            if (it == pins.end())
            {
                return std::nullopt;
            }
            return util::GetNodeGraphPinPosition(graph, metrics, *node, static_cast<int>(it - pins.begin()), output);
        };

        const float radius = 6.f * metrics.unit;
        for (const auto& link : graph.links)
        {
            const auto from = pinPosition(link.fromNode, link.fromPin, true);
            const auto to = pinPosition(link.toNode, link.toPin, false);
            if (!from || !to)
            {
                continue;
            }
            const auto isReroute = [&graph](const int id)
            {
                const auto node = std::ranges::find(graph.nodes, id, &NodeGraphNode::id);
                return node != graph.nodes.end() && node->reroute;
            };
            const bool fromReroute = isReroute(link.fromNode);
            const bool toReroute = isReroute(link.toNode);
            auto previous = *from;
            for (int i = 1; i <= segments; ++i)
            {
                const auto next = util::GetNodeGraphCurvePoint(*from, *to, metrics.unit, static_cast<float>(i) / segments,
                                                               fromReroute, toReroute);
                const math::Vec2 segment = { next.x - previous.x, next.y - previous.y };
                const float length = segment.x * segment.x + segment.y * segment.y;
                const float t = length > 0.f
                    ? std::clamp(((graph.mouse.x - previous.x) * segment.x + (graph.mouse.y - previous.y) * segment.y) / length, 0.f, 1.f)
                    : 0.f;
                const float dx = graph.mouse.x - previous.x - segment.x * t;
                const float dy = graph.mouse.y - previous.y - segment.y * t;
                if (dx * dx + dy * dy <= radius * radius)
                {
                    return link;
                }
                previous = next;
            }
        }
        return std::nullopt;
    }

    static bool PressLink(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        constexpr double doubleClickTime = 400.0;
        const auto link = HitTestLink(graph, metrics);
        if (!link)
        {
            graph.clickedLink = {};
            return false;
        }

        const double now = time::Now();
        const bool doubleClick = graph.clickedLink.toNode == link->toNode && graph.clickedLink.toPin == link->toPin &&
            now - graph.clickedLinkTime < doubleClickTime;
        graph.clickedLink = doubleClick ? NodeGraphLink{} : *link;
        graph.clickedLinkTime = now;
        if (doubleClick)
        {
            const math::Vec2 position = { (graph.mouse.x - graph.pan.x) / metrics.unit, (graph.mouse.y - graph.pan.y) / metrics.unit };
            graph.events.push_back({ NodeGraphEventKind::LinkSplitRequested, -1, -1, {}, position, *link });
        }
        return doubleClick;
    }

    static void Changed(NodeGraphComponent& graph)
    {
        graph.events.push_back({ NodeGraphEventKind::Changed });
    }

    static void CommitEdit(NodeGraphComponent& graph)
    {
        if (graph.editNode < 0)
        {
            return;
        }
        graph.events.push_back({ NodeGraphEventKind::FieldCommitted, graph.editNode, graph.editField, graph.editText });
        graph.editNode = -1;
        graph.meshDirty = true;
    }

    static void StartLink(NodeGraphComponent& graph, const NodeGraphHit& hit)
    {
        graph.drag = NodeGraphDrag::Link;
        graph.linkNode = hit.node;
        graph.linkPin = hit.pin;
        graph.linkFromOutput = hit.output;
        if (hit.output)
        {
            return;
        }

        const auto link = std::ranges::find_if(graph.links, [&hit](const NodeGraphLink& l) { return l.toNode == hit.node && l.toPin == hit.pin; });
        if (link != graph.links.end())
        {
            graph.linkNode = link->fromNode;
            graph.linkPin = link->fromPin;
            graph.linkFromOutput = true;
            graph.links.erase(link);
            Changed(graph);
        }
    }

    static void FinishLink(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        auto hit = HitTest(graph, metrics);
        const auto target = std::ranges::find(graph.nodes, hit.node, &NodeGraphNode::id);
        if (target != graph.nodes.end() && target->reroute)
        {
            hit.output = !graph.linkFromOutput;
            hit.pin = hit.output ? target->outputs.front() : target->inputs.front();
        }
        if (hit.pin.empty() || hit.output == graph.linkFromOutput || hit.node == graph.linkNode)
        {
            return;
        }

        NodeGraphLink link = graph.linkFromOutput
            ? NodeGraphLink{ graph.linkNode, graph.linkPin, hit.node, hit.pin }
            : NodeGraphLink{ hit.node, hit.pin, graph.linkNode, graph.linkPin };
        std::erase_if(graph.links, [&link](const NodeGraphLink& l) { return l.toNode == link.toNode && l.toPin == link.toPin; });
        graph.links.push_back(link);
        Changed(graph);
    }

    static void LeftPressed(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        const auto hit = HitTest(graph, metrics);
        CommitEdit(graph);
        graph.focused = true;
        graph.dragMoved = false;
        graph.meshDirty = true;

        if (!hit.pin.empty())
        {
            StartLink(graph, hit);
            return;
        }

        graph.selected = hit.node;
        if (hit.node < 0)
        {
            if (PressLink(graph, metrics))
            {
                return;
            }
            graph.drag = NodeGraphDrag::Pan;
            graph.dragOffset = { graph.mouse.x - graph.pan.x, graph.mouse.y - graph.pan.y };
            return;
        }

        const auto node = std::ranges::find(graph.nodes, hit.node, &NodeGraphNode::id);
        if (hit.field >= 0)
        {
            if (node->fields[hit.field].editable)
            {
                graph.editNode = hit.node;
                graph.editField = hit.field;
                graph.editText = node->fields[hit.field].value;
            }
            else
            {
                graph.pressedNode = hit.node;
                graph.pressedField = hit.field;
            }
            return;
        }

        const auto position = util::GetNodeGraphNodePosition(graph, metrics, *node);
        graph.drag = NodeGraphDrag::Node;
        graph.dragOffset = { graph.mouse.x - position.x, graph.mouse.y - position.y };
    }

    static void LeftReleased(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        if (graph.pressedNode < 0)
        {
            return;
        }

        const auto hit = HitTest(graph, metrics);
        if (hit.node == graph.pressedNode && hit.field == graph.pressedField)
        {
            graph.events.push_back({ NodeGraphEventKind::FieldPressed, hit.node, hit.field });
        }
        graph.pressedNode = -1;
    }

    static void RightReleased(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        const auto hit = HitTest(graph, metrics);
        CommitEdit(graph);
        graph.focused = true;
        graph.meshDirty = true;

        const auto node = std::ranges::find(graph.nodes, hit.node, &NodeGraphNode::id);
        const bool reroute = node != graph.nodes.end() && node->reroute;
        if (!hit.pin.empty() && !reroute)
        {
            const auto removed = std::erase_if(graph.links, [&hit](const NodeGraphLink& l)
            {
                return hit.output ? l.fromNode == hit.node && l.fromPin == hit.pin : l.toNode == hit.node && l.toPin == hit.pin;
            });
            if (removed > 0)
            {
                Changed(graph);
            }
            return;
        }

        graph.selected = hit.node;
        const math::Vec2 position = { (graph.mouse.x - graph.pan.x) / metrics.unit, (graph.mouse.y - graph.pan.y) / metrics.unit };
        graph.events.push_back({ NodeGraphEventKind::ContextRequested, hit.node, -1, {}, position });
    }

    static void DeleteSelected(NodeGraphComponent& graph)
    {
        const auto node = std::ranges::find(graph.nodes, graph.selected, &NodeGraphNode::id);
        if (node == graph.nodes.end() || !node->deletable)
        {
            return;
        }

        const int id = node->id;
        const auto source = std::ranges::find(graph.links, id, &NodeGraphLink::toNode);
        if (node->reroute && source != graph.links.end())
        {
            const NodeGraphLink from = *source;
            for (auto& link : graph.links)
            {
                if (link.fromNode == id)
                {
                    link.fromNode = from.fromNode;
                    link.fromPin = from.fromPin;
                }
            }
        }
        graph.nodes.erase(node);
        std::erase_if(graph.links, [id](const NodeGraphLink& l) { return l.fromNode == id || l.toNode == id; });
        graph.selected = -1;
        Changed(graph);
    }

    static void Zoom(NodeGraphComponent& graph, const float scrollDelta)
    {
        constexpr float minZoom = 0.3f;
        constexpr float maxZoom = 2.f;
        const float step = std::clamp(-scrollDelta * 0.03f, -0.15f, 0.15f);
        float zoom = std::clamp(graph.zoom * std::exp(step), minZoom, maxZoom);
        if ((graph.zoom - 1.f) * (zoom - 1.f) < 0.f)
        {
            zoom = 1.f;
        }

        const float ratio = zoom / graph.zoom;
        graph.pan = {
            graph.mouse.x - (graph.mouse.x - graph.pan.x) * ratio,
            graph.mouse.y - (graph.mouse.y - graph.pan.y) * ratio
        };
        graph.zoom = zoom;
        graph.meshDirty = true;
        for (auto& layer : graph.layers)
        {
            layer.material = nullptr;
        }
    }

    static void HandleKey(NodeGraphComponent& graph, const input::Key key, const input::InputComponent& input)
    {
        const bool command = input::InputUtil::IsSuperDown(&input) || input::InputUtil::IsCtrlDown(&input);
        graph.meshDirty = true;

        if (command)
        {
            switch (key)
            {
                case input::Key::S:
                    CommitEdit(graph);
                    graph.events.push_back({ NodeGraphEventKind::Save });
                    break;
                case input::Key::Z:
                    graph.events.push_back({ input::InputUtil::IsShiftDown(&input) ? NodeGraphEventKind::Redo : NodeGraphEventKind::Undo });
                    break;
                case input::Key::Y:
                    graph.events.push_back({ NodeGraphEventKind::Redo });
                    break;
                default:
                    break;
            }
            return;
        }

        if (graph.editNode >= 0)
        {
            if (key == input::Key::Enter || key == input::Key::NumEnter)
            {
                CommitEdit(graph);
            }
            else if (key == input::Key::Escape)
            {
                graph.editNode = -1;
            }
            else if (key == input::Key::Backspace)
            {
                if (!graph.editText.empty())
                {
                    graph.editText.pop_back();
                }
            }
            else if (const char c = input::InputUtil::GetCharForKey(key, &input))
            {
                graph.editText += c;
            }
            return;
        }

        if (key == input::Key::Backspace || key == input::Key::Delete)
        {
            DeleteSelected(graph);
        }
        else if (key == input::Key::Escape)
        {
            graph.focused = false;
            graph.selected = -1;
        }
    }

    ecs::SystemDeclaration NodeGraphSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Node Graph System")
                    .WithComponent<components::NodeGraphComponent>()
                    .WithComponent<const components::RectTransformComponent>()
                    .WithComponent<const components::WidgetComponent>()
                    .WithComponent<const components::MouseInputComponent>()
                    .WithComponent<components::KeyInputComponent>()
                    .WithSingletonComponent<const input::InputComponent>()
                    .WithDependency<UIMouseInputSystem>()
                    .WithDependency<UIKeyboardInputSystem>();
    }

    void NodeGraphSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("NodeGraphSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* graphs = updateData.GetComponentArray<components::NodeGraphComponent>();
            const auto* transforms = updateData.GetComponentArray<const components::RectTransformComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            const auto* mouseComps = updateData.GetComponentArray<const components::MouseInputComponent>();
            auto* keyComps = updateData.GetComponentArray<components::KeyInputComponent>();
            const auto* input = updateData.GetSingletonComponent<const input::InputComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                auto& graph = graphs[i];
                const auto& rect = transforms[i].rect;
                const auto& widget = widgets[i];
                const auto& mouse = mouseComps[i];
                auto& keys = keyComps[i];

                const bool visible = widget.visibility == Visibility::Visible && widget.parentVisibility == Visibility::Visible;
                auto metrics = util::GetNodeGraphMetrics(graph);
                if (!visible || !metrics)
                {
                    graph.focused = false;
                    keys.keyMask = input::Key::Unknown;
                    continue;
                }

                const math::Vec2 position = { static_cast<float>(input->mouseX - rect.topLeft.x), static_cast<float>(input->mouseY - rect.topLeft.y) };
                const bool moved = position != graph.mouse;
                graph.mouse = position;

                const bool mouseDown = input::InputUtil::IsMouseButtonDown(input, input::MouseButton::Left);
                if (mouseDown && !graph.mouseWasDown && !mouse.hovered && graph.focused)
                {
                    CommitEdit(graph);
                    graph.focused = false;
                }
                graph.mouseWasDown = mouseDown;

                for (const auto& event : mouse.mouseEvents)
                {
                    const bool zooming = input::InputUtil::IsCtrlDown(input) || input::InputUtil::IsSuperDown(input);
                    if (zooming && event.scrollDelta != 0)
                    {
                        Zoom(graph, static_cast<float>(event.scrollDelta));
                        metrics = util::GetNodeGraphMetrics(graph);
                    }
                    else if (event.scrollDelta != 0 || event.horizontalScrollDelta != 0.f)
                    {
                        graph.pan.x -= event.horizontalScrollDelta;
                        graph.pan.y -= static_cast<float>(event.scrollDelta);
                        graph.meshDirty = true;
                    }
                    else if (event.button == input::MouseButton::Left && event.state == input::KeyState::Down)
                    {
                        LeftPressed(graph, *metrics);
                    }
                    else if (event.button == input::MouseButton::Left && event.state == input::KeyState::Up)
                    {
                        LeftReleased(graph, *metrics);
                    }
                    else if (event.button == input::MouseButton::Right && event.state == input::KeyState::Up)
                    {
                        RightReleased(graph, *metrics);
                    }
                }

                if (graph.drag != NodeGraphDrag::None)
                {
                    if (moved && graph.drag == NodeGraphDrag::Pan)
                    {
                        graph.pan = { graph.mouse.x - graph.dragOffset.x, graph.mouse.y - graph.dragOffset.y };
                    }
                    else if (moved && graph.drag == NodeGraphDrag::Node)
                    {
                        const auto node = std::ranges::find(graph.nodes, graph.selected, &NodeGraphNode::id);
                        if (node != graph.nodes.end())
                        {
                            node->position = {
                                (graph.mouse.x - graph.dragOffset.x - graph.pan.x) / metrics->unit,
                                (graph.mouse.y - graph.dragOffset.y - graph.pan.y) / metrics->unit
                            };
                            graph.dragMoved = true;
                        }
                    }
                    graph.meshDirty |= moved;

                    if (!mouseDown)
                    {
                        if (graph.drag == NodeGraphDrag::Link)
                        {
                            FinishLink(graph, *metrics);
                        }
                        else if (graph.drag == NodeGraphDrag::Node && graph.dragMoved)
                        {
                            Changed(graph);
                        }
                        graph.drag = NodeGraphDrag::None;
                        graph.meshDirty = true;
                    }
                }

                if (graph.focused)
                {
                    for (auto it = keys.keyEvents.rbegin(); it != keys.keyEvents.rend(); ++it)
                    {
                        if (it->state == input::KeyState::Down)
                        {
                            HandleKey(graph, it->key, *input);
                        }
                    }
                }
                keys.keyMask = graph.focused ? static_cast<input::Key>(0xFFFFFFFF) : input::Key::Unknown;
            }
        });
    }
}
