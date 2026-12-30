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

    static std::vector<const NodeGraphNode*> HitOrder(const NodeGraphComponent& graph)
    {
        std::vector<const NodeGraphNode*> ret = {};
        std::vector<const NodeGraphNode*> containers = {};
        for (auto node = graph.nodes.rbegin(); node != graph.nodes.rend(); ++node)
        {
            (node->sectionPins.empty() ? ret : containers).push_back(&*node);
        }
        std::ranges::stable_sort(containers, std::greater<>{}, [&graph](const NodeGraphNode* node)
        {
            return util::GetNodeGraphDepth(graph, *node);
        });
        ret.insert(ret.end(), containers.begin(), containers.end());
        return ret;
    }

    static NodeGraphHit HitTest(const NodeGraphComponent& graph, const NodeGraphMetrics& source)
    {
        const auto metrics = util::CacheNodeGraphLayout(graph, source);
        const float pinRadius = 9.f * metrics.unit;
        const auto mouse = graph.mouse;
        const auto near = [&mouse, pinRadius](const math::Vec2& pin)
        {
            return std::abs(mouse.x - pin.x) <= pinRadius && std::abs(mouse.y - pin.y) <= pinRadius;
        };
        for (const auto* node : HitOrder(graph))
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

            for (const auto& section : node->sectionPins)
            {
                const auto pin = util::FindNodeGraphPin(graph, metrics, node->id, section, true);
                if (pin && near(*pin))
                {
                    return { node->id, -1, section, true };
                }
            }
            for (const auto& data : node->startOutputs)
            {
                const auto pin = util::FindNodeGraphPin(graph, metrics, node->id, data, true);
                if (pin && near(*pin))
                {
                    return { node->id, -1, data, true };
                }
            }
            for (const bool output : { false, true })
            {
                const auto& pins = output ? node->outputs : node->inputs;
                for (int i = 0; i < static_cast<int>(pins.size()); ++i)
                {
                    if (near(util::GetNodeGraphPinPosition(graph, metrics, *node, i, output)))
                    {
                        return { node->id, -1, pins[i], output };
                    }
                }
            }

            const auto position = util::GetNodeGraphNodePosition(graph, metrics, *node);
            const auto size = util::GetNodeGraphNodeSize(graph, metrics, *node);
            if (mouse.x < position.x || mouse.x >= position.x + size.x || mouse.y < position.y || mouse.y >= position.y + size.y)
            {
                continue;
            }
            if (!node->sectionPins.empty())
            {
                for (size_t i = 0; i < node->sectionPins.size(); ++i)
                {
                    const auto origin = util::GetNodeGraphSectionOrigin(graph, metrics, *node, i);
                    const auto section = util::GetNodeGraphSectionSize(graph, metrics, *node, i);
                    if (mouse.x >= origin.x && mouse.x < origin.x + section.x && mouse.y >= origin.y && mouse.y < origin.y + section.y)
                    {
                        return {};
                    }
                }
                return { node->id };
            }
            const float row = (mouse.y - position.y - metrics.headerHeight) / metrics.rowHeight;
            const int field = row >= 0.f && row < static_cast<float>(node->fields.size()) ? static_cast<int>(row) : -1;
            return { node->id, field };
        }
        return {};
    }

    static std::optional<NodeGraphLink> HitTestLink(const NodeGraphComponent& graph, const NodeGraphMetrics& source)
    {
        const auto metrics = util::CacheNodeGraphLayout(graph, source);
        constexpr int segments = 48;

        const float radius = 6.f * metrics.unit;
        for (const auto& link : graph.links)
        {
            const auto from = util::FindNodeGraphPin(graph, metrics, link.fromNode, link.fromPin, true);
            const auto to = util::FindNodeGraphPin(graph, metrics, link.toNode, link.toPin, false);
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
            const auto section = util::FindNodeGraphSection(util::GetNodeGraphSections(graph, metrics), graph.mouse);
            const auto origin = section.node != 0 ? section.min : graph.pan;
            const math::Vec2 local = { (graph.mouse.x - origin.x) / metrics.unit, (graph.mouse.y - origin.y) / metrics.unit };
            graph.events.push_back({ NodeGraphEventKind::LinkSplitRequested, -1, -1, {}, local, *link, section.node, section.section });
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

    static bool IsLinkScoped(const NodeGraphComponent& graph, NodeGraphLink link)
    {
        const auto find = [&graph](const int id) { return std::ranges::find(graph.nodes, id, &NodeGraphNode::id); };
        const auto to = find(link.toNode);
        auto from = find(link.fromNode);
        for (size_t i = 0; from != graph.nodes.end() && from->reroute && i <= graph.nodes.size(); ++i)
        {
            const auto source = std::ranges::find(graph.links, from->id, &NodeGraphLink::toNode);
            if (source == graph.links.end())
            {
                return true;
            }
            link.fromPin = source->fromPin;
            from = find(source->fromNode);
        }
        if (from == graph.nodes.end() || to == graph.nodes.end())
        {
            return false;
        }
        if (to->reroute)
        {
            return true;
        }
        const bool intoItself = !to->sectionPins.empty() && util::IsNodeGraphWithin(graph, from->id, to->id);
        const bool thenIntoItself = !from->sectionPins.empty() && link.fromPin == "then" && util::IsNodeGraphWithin(graph, to->id, from->id);
        if (intoItself || thenIntoItself)
        {
            return true;
        }
        const bool section = std::ranges::contains(from->sectionPins, link.fromPin);
        if (link.toPin == "in")
        {
            return section ? to->parent == from->id && to->section == link.fromPin
                           : to->parent == from->parent && to->section == from->section;
        }
        if (std::ranges::contains(from->startOutputs, link.fromPin))
        {
            return from->id != to->id && util::IsNodeGraphWithin(graph, to->id, from->id);
        }
        return util::IsNodeGraphScopeVisible(graph, from->parent, from->section, to->id);
    }

    static void RemoveCrossingStatements(NodeGraphComponent& graph)
    {
        std::erase_if(graph.links, [&graph](const NodeGraphLink& link) { return link.toPin == "in" && !IsLinkScoped(graph, link); });
    }

    static void DropNode(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        const auto node = std::ranges::find(graph.nodes, graph.selected, &NodeGraphNode::id);
        if (node == graph.nodes.end())
        {
            return;
        }

        const auto position = util::GetNodeGraphNodePosition(graph, metrics, *node);
        auto sections = graph.dropTargets;
        std::erase_if(sections, [&graph, &node](const auto& section) { return util::IsNodeGraphWithin(graph, section.node, node->id); });
        for (auto& section : sections)
        {
            if (section.node == node->parent && section.section == node->section)
            {
                section.max = { section.max.x + 150.f * metrics.unit, section.max.y + 100.f * metrics.unit };
            }
        }

        const auto target = util::FindNodeGraphSection(sections, graph.mouse);
        if (target.node != node->parent || target.section != node->section)
        {
            node->parent = target.node;
            node->section = target.section;
            const auto origin = util::GetNodeGraphParentOrigin(graph, metrics, *node);
            node->position = { (position.x - origin.x) / metrics.unit, (position.y - origin.y) / metrics.unit };
        }
        if (node->parent != 0)
        {
            node->position = { std::max(0.f, node->position.x), std::max(0.f, node->position.y) };
        }
        RemoveCrossingStatements(graph);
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
        if (!IsLinkScoped(graph, link))
        {
            return;
        }
        std::erase_if(graph.links, [&link](const NodeGraphLink& l) { return l.toNode == link.toNode && l.toPin == link.toPin; });
        graph.links.push_back(link);
        Changed(graph);
    }

    struct NodeGraphResizeHit
    {
        const NodeGraphNode* node = nullptr;
        bool width = false;
        int section = -1;
    };

    static NodeGraphResizeHit FindResizeEdge(const NodeGraphComponent& graph, const NodeGraphMetrics& source)
    {
        const auto metrics = util::CacheNodeGraphLayout(graph, source);
        const float reach = 7.f * metrics.unit;
        const auto mouse = graph.mouse;
        for (const auto* node : HitOrder(graph))
        {
            if (node->sectionPins.empty())
            {
                continue;
            }
            const auto position = util::GetNodeGraphNodePosition(graph, metrics, *node);
            const auto size = util::GetNodeGraphNodeSize(graph, metrics, *node);
            if (mouse.x < position.x || mouse.x > position.x + size.x + reach || mouse.y < position.y || mouse.y > position.y + size.y + reach)
            {
                continue;
            }

            const bool right = std::abs(mouse.x - position.x - size.x) <= reach;
            const bool corner = mouse.x >= position.x + size.x - 3.f * reach && mouse.y >= position.y + size.y - 3.f * reach;
            int section = -1;
            for (size_t i = 0; i < node->sectionPins.size(); ++i)
            {
                const auto origin = util::GetNodeGraphSectionOrigin(graph, metrics, *node, i);
                const float bottom = origin.y + util::GetNodeGraphSectionSize(graph, metrics, *node, i).y;
                const bool last = i + 1 == node->sectionPins.size();
                if (std::abs(mouse.y - bottom) <= reach || (last && (corner || std::abs(mouse.y - position.y - size.y) <= reach)))
                {
                    section = static_cast<int>(i);
                    break;
                }
            }
            if (right || corner || section >= 0)
            {
                return { node, right || corner, section };
            }
        }
        return {};
    }

    static bool BlocksResize(const NodeGraphComponent& graph, const NodeGraphHit& hit)
    {
        const auto over = std::ranges::find(graph.nodes, hit.node, &NodeGraphNode::id);
        return !hit.pin.empty() || (over != graph.nodes.end() && over->sectionPins.empty());
    }

    static bool StartResize(NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const NodeGraphHit& hit)
    {
        const auto [node, width, section] = FindResizeEdge(graph, metrics);
        if (!node || BlocksResize(graph, hit))
        {
            return false;
        }

        const auto extent = util::GetNodeGraphSectionSize(graph, metrics, *node, section < 0 ? 0 : static_cast<size_t>(section));
        graph.selected = node->id;
        graph.drag = NodeGraphDrag::Resize;
        graph.resizeWidth = width;
        graph.resizeSection = section;
        graph.resizeStart = graph.mouse;
        graph.resizeSize = { extent.x / metrics.unit, extent.y / metrics.unit };
        graph.resizeNextHeight = 0.f;
        if (section >= 0 && static_cast<size_t>(section) + 1 < node->sectionPins.size())
        {
            graph.resizeNextHeight = util::GetNodeGraphSectionSize(graph, metrics, *node, section + 1).y / metrics.unit;
        }
        graph.resizePositions.clear();
        graph.resizeSizes.clear();
        const auto cached = util::CacheNodeGraphLayout(graph, metrics);
        for (const auto& other : graph.nodes)
        {
            const auto otherSize = util::GetNodeGraphNodeSize(graph, cached, other);
            graph.resizePositions[other.id] = other.position;
            graph.resizeSizes[other.id] = { otherSize.x / metrics.unit, otherSize.y / metrics.unit };
        }
        return true;
    }

    static std::set<int> FindDownstream(const NodeGraphComponent& graph, const int container, std::set<int> pushed)
    {
        const auto& owner = *std::ranges::find(graph.nodes, container, &NodeGraphNode::id);
        const auto sibling = [&graph, &owner](const int id)
        {
            const auto node = std::ranges::find(graph.nodes, id, &NodeGraphNode::id);
            return node != graph.nodes.end() && id != owner.id && node->parent == owner.parent && node->section == owner.section;
        };

        std::vector<int> pending(pushed.begin(), pushed.end());
        pending.push_back(container);
        while (!pending.empty())
        {
            const int id = pending.back();
            pending.pop_back();
            for (const auto& link : graph.links)
            {
                if (link.fromNode == id && sibling(link.toNode) && pushed.insert(link.toNode).second)
                {
                    pending.push_back(link.toNode);
                }
            }
        }

        for (bool added = true; added;)
        {
            added = false;
            for (const auto& link : graph.links)
            {
                if (!pushed.contains(link.toNode) || link.toPin == "in" || !sibling(link.fromNode) || pushed.contains(link.fromNode))
                {
                    continue;
                }
                const bool shared = std::ranges::any_of(graph.links, [&link, &pushed](const NodeGraphLink& other)
                {
                    return other.fromNode == link.fromNode && !pushed.contains(other.toNode);
                });
                if (!shared)
                {
                    pushed.insert(link.fromNode);
                    added = true;
                }
            }
        }
        return pushed;
    }

    static void PushNeighbours(NodeGraphComponent& graph, const NodeGraphMetrics& metrics, int container)
    {
        for (size_t depth = 0; container != 0 && depth <= graph.nodes.size(); ++depth)
        {
            const auto owner = std::ranges::find(graph.nodes, container, &NodeGraphNode::id);
            if (owner == graph.nodes.end())
            {
                return;
            }
            const auto size = util::GetNodeGraphNodeSize(graph, metrics, *owner);
            const auto before = graph.resizeSizes[container];
            const math::Vec2 growth = { std::max(0.f, std::round(size.x / metrics.unit - before.x)),
                                        std::max(0.f, std::round(size.y / metrics.unit - before.y)) };
            if (growth.x == 0.f && growth.y == 0.f)
            {
                return;
            }

            const auto origin = graph.resizePositions[container];
            std::set<int> right = {};
            std::set<int> below = {};
            for (const auto& node : graph.nodes)
            {
                if (node.id == container || node.parent != owner->parent || node.section != owner->section)
                {
                    continue;
                }
                const auto position = graph.resizePositions[node.id];
                if (position.x >= origin.x + before.x - 1.f)
                {
                    right.insert(node.id);
                }
                if (position.y >= origin.y + before.y - 1.f)
                {
                    below.insert(node.id);
                }
            }
            if (growth.x > 0.f)
            {
                right = FindDownstream(graph, container, right);
            }

            for (auto& node : graph.nodes)
            {
                if (right.contains(node.id))
                {
                    node.position.x += growth.x;
                }
                if (below.contains(node.id))
                {
                    node.position.y += growth.y;
                }
            }
            container = owner->parent;
        }
    }

    static void Resize(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        const auto node = std::ranges::find(graph.nodes, graph.selected, &NodeGraphNode::id);
        if (node == graph.nodes.end())
        {
            return;
        }
        for (auto& other : graph.nodes)
        {
            if (const auto it = graph.resizePositions.find(other.id); it != graph.resizePositions.end())
            {
                other.position = it->second;
            }
        }
        if (graph.resizeWidth)
        {
            node->width = std::round(std::max(util::NodeGraphContainer::MinWidth,
                                              graph.resizeSize.x + (graph.mouse.x - graph.resizeStart.x) / metrics.unit));
        }
        if (graph.resizeSection >= 0)
        {
            node->sectionHeights.resize(node->sectionPins.size(), 0.f);
            node->sectionHeights[graph.resizeSection] = std::round(std::max(util::NodeGraphContainer::MinHeight,
                graph.resizeSize.y + (graph.mouse.y - graph.resizeStart.y) / metrics.unit));
            if (graph.resizeNextHeight > 0.f)
            {
                const float moved = util::GetNodeGraphSectionSize(graph, metrics, *node, graph.resizeSection).y / metrics.unit -
                    graph.resizeSize.y;
                node->sectionHeights[graph.resizeSection + 1] = std::round(std::max(util::NodeGraphContainer::MinHeight,
                    graph.resizeNextHeight - moved));
            }
        }
        PushNeighbours(graph, metrics, node->id);
        graph.dragMoved = true;
    }

    static void FinishResize(NodeGraphComponent& graph, const NodeGraphMetrics& metrics)
    {
        const auto node = std::ranges::find(graph.nodes, graph.selected, &NodeGraphNode::id);
        if (node == graph.nodes.end() || !graph.dragMoved)
        {
            return;
        }
        if (graph.resizeWidth)
        {
            node->width = std::round(util::GetNodeGraphSectionSize(graph, metrics, *node, 0).x / metrics.unit);
        }
        if (graph.resizeSection >= 0)
        {
            node->sectionHeights[graph.resizeSection] = std::round(
                util::GetNodeGraphSectionSize(graph, metrics, *node, static_cast<size_t>(graph.resizeSection)).y / metrics.unit);
            if (graph.resizeNextHeight > 0.f)
            {
                node->sectionHeights[graph.resizeSection + 1] = std::round(
                    util::GetNodeGraphSectionSize(graph, metrics, *node, static_cast<size_t>(graph.resizeSection) + 1).y / metrics.unit);
            }
        }
        Changed(graph);
    }

    static void UpdateCursor(NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const bool hovered)
    {
        bool width = false;
        bool height = false;
        if (graph.drag == NodeGraphDrag::Resize)
        {
            width = graph.resizeWidth;
            height = graph.resizeSection >= 0;
        }
        else if (graph.drag == NodeGraphDrag::None && hovered)
        {
            auto resize = FindResizeEdge(graph, metrics);
            if (resize.node && BlocksResize(graph, HitTest(graph, metrics)))
            {
                resize = {};
            }
            width = resize.node && resize.width;
            height = resize.node && resize.section >= 0;
        }

        const auto cursor = width && height ? MouseCursor::ResizeTopLeftBottomRight
            : width ? MouseCursor::ResizeLeftRight
            : height ? MouseCursor::ResizeUpDown
            : MouseCursor::Arrow;
        if (cursor != graph.cursor)
        {
            MouseCursorUtil::SetMouseCursor(cursor);
            graph.cursor = cursor;
        }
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

        if (StartResize(graph, metrics, hit))
        {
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
        graph.dropTargets = util::GetNodeGraphSections(graph, metrics);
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
        const auto section = util::FindNodeGraphSection(util::GetNodeGraphSections(graph, metrics), graph.mouse);
        const auto origin = section.node != 0 ? section.min : graph.pan;
        const math::Vec2 position = { (graph.mouse.x - origin.x) / metrics.unit, (graph.mouse.y - origin.y) / metrics.unit };
        graph.events.push_back({ NodeGraphEventKind::ContextRequested, hit.node, -1, {}, position, {}, section.node, section.section });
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
        std::set<int> removed = {};
        for (const auto& other : graph.nodes)
        {
            if (util::IsNodeGraphWithin(graph, other.id, id))
            {
                removed.insert(other.id);
            }
        }
        std::erase_if(graph.nodes, [&removed](const NodeGraphNode& n) { return removed.contains(n.id); });
        std::erase_if(graph.links, [&removed](const NodeGraphLink& l) { return removed.contains(l.fromNode) || removed.contains(l.toNode); });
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
                    if (graph.cursor != MouseCursor::Arrow)
                    {
                        MouseCursorUtil::SetMouseCursor(MouseCursor::Arrow);
                        graph.cursor = MouseCursor::Arrow;
                    }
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
                            const auto origin = util::GetNodeGraphParentOrigin(graph, *metrics, *node);
                            node->position = {
                                (graph.mouse.x - graph.dragOffset.x - origin.x) / metrics->unit,
                                (graph.mouse.y - graph.dragOffset.y - origin.y) / metrics->unit
                            };
                            graph.dragMoved = true;
                        }
                    }
                    else if (moved && graph.drag == NodeGraphDrag::Resize)
                    {
                        Resize(graph, *metrics);
                    }
                    graph.meshDirty |= moved;

                    if (!mouseDown)
                    {
                        if (graph.drag == NodeGraphDrag::Resize)
                        {
                            FinishResize(graph, *metrics);
                        }
                        else if (graph.drag == NodeGraphDrag::Link)
                        {
                            FinishLink(graph, *metrics);
                        }
                        else if (graph.drag == NodeGraphDrag::Node && graph.dragMoved)
                        {
                            DropNode(graph, *metrics);
                            Changed(graph);
                        }
                        graph.drag = NodeGraphDrag::None;
                        graph.meshDirty = true;
                    }
                }

                if (moved || graph.meshDirty)
                {
                    UpdateCursor(graph, *metrics, mouse.hovered);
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
