#include "NodeGraphLayout.h"

#include "engine/Application.h"
#include "engine/asset/builder/FontBlueprint.h"
#include "platform/IWindow.h"

namespace se::ui::util
{
    std::optional<NodeGraphMetrics> GetNodeGraphMetrics(const components::NodeGraphComponent& graph)
    {
        if (!graph.font.IsSet())
        {
            return std::nullopt;
        }

        const auto font = graph.font.GetAsset();
        NodeGraphMetrics metrics = {};
        const float contentScale = Application::Get()->GetWindow()->GetContentScale();
        metrics.unit = contentScale * graph.zoom;
        const float textSize = static_cast<float>(graph.fontSize) * metrics.unit;
        metrics.textSize = static_cast<int>(std::round(textSize));

        const int nativeSize = static_cast<int>(graph.fontSize * contentScale);
        if (graph.zoom == 1.f && nativeSize <= asset::builder::FontBlueprint::BitmapCutoffSize)
        {
            metrics.pixelSize = nativeSize;
            metrics.scale = contentScale;
        }
        else
        {
            metrics.pixelSize = std::max(metrics.textSize, asset::builder::FontBlueprint::BitmapCutoffSize + 1);
            metrics.scale = textSize / asset::builder::FontBlueprint::Scale;
        }
        metrics.advance = font->GetCharData(' ', metrics.pixelSize).advanceWidth * metrics.scale;
        metrics.lineHeight = std::ceil(font->GetLineHeight(metrics.textSize));
        metrics.headerHeight = std::round(24.f * metrics.unit);
        metrics.rowHeight = std::round(22.f * metrics.unit);
        return metrics;
    }

    static const components::NodeGraphNode* FindNode(const components::NodeGraphComponent& graph, const int id)
    {
        const auto it = std::ranges::find(graph.nodes, id, &components::NodeGraphNode::id);
        return it == graph.nodes.end() ? nullptr : &*it;
    }

    NodeGraphMetrics CacheNodeGraphLayout(const components::NodeGraphComponent& graph, NodeGraphMetrics metrics)
    {
        metrics.cache = std::make_shared<NodeGraphLayoutCache>();
        metrics.cache->nodes.reserve(graph.nodes.size());
        for (const auto& node : graph.nodes)
        {
            metrics.cache->nodes.emplace(node.id, &node);
            if (node.parent != 0)
            {
                metrics.cache->children[node.parent].push_back(&node);
            }
        }
        return metrics;
    }

    const components::NodeGraphNode* FindNodeGraphNode(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                                       const int id)
    {
        if (!metrics.cache)
        {
            return FindNode(graph, id);
        }
        const auto it = metrics.cache->nodes.find(id);
        return it == metrics.cache->nodes.end() ? nullptr : it->second;
    }

    static float GetContainerColumn(const NodeGraphMetrics& metrics, const components::NodeGraphNode& container)
    {
        size_t characters = 0;
        for (const auto& input : container.inputs)
        {
            characters = std::max(characters, input.size());
        }
        return std::round(std::max(NodeGraphContainer::PinColumn * metrics.unit, static_cast<float>(characters + 3) * metrics.advance));
    }

    static size_t GetSectionIndex(const components::NodeGraphNode& container, const std::string& section)
    {
        const auto it = std::ranges::find(container.sectionPins, section);
        return it == container.sectionPins.end() ? 0 : static_cast<size_t>(it - container.sectionPins.begin());
    }

    math::Vec2 GetNodeGraphParentOrigin(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                        const components::NodeGraphNode& node)
    {
        const auto* parent = node.parent != 0 ? FindNodeGraphNode(graph, metrics, node.parent) : nullptr;
        return parent ? GetNodeGraphSectionOrigin(graph, metrics, *parent, GetSectionIndex(*parent, node.section)) : graph.pan;
    }

    math::Vec2 GetNodeGraphNodePosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const components::NodeGraphNode& node)
    {
        if (metrics.cache)
        {
            if (const auto it = metrics.cache->positions.find(&node); it != metrics.cache->positions.end())
            {
                return it->second;
            }
        }
        const auto origin = GetNodeGraphParentOrigin(graph, metrics, node);
        const math::Vec2 position = { std::round(node.position.x * metrics.unit + origin.x),
                                      std::round(node.position.y * metrics.unit + origin.y) };
        if (metrics.cache)
        {
            metrics.cache->positions.emplace(&node, position);
        }
        return position;
    }

    static math::Vec2 MeasureSection(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                     const components::NodeGraphNode& container, const size_t index)
    {
        const float height = index < container.sectionHeights.size() ? container.sectionHeights[index] : 0.f;
        math::Vec2 size = { std::max(NodeGraphContainer::MinWidth, container.width) * metrics.unit,
                            std::max(NodeGraphContainer::MinHeight, height) * metrics.unit };
        const auto include = [&](const components::NodeGraphNode& child)
        {
            const bool dragged = graph.drag == components::NodeGraphDrag::Node && child.id == graph.selected;
            if (child.parent != container.id || child.reroute || dragged)
            {
                return;
            }
            const auto childSize = GetNodeGraphNodeSize(graph, metrics, child);
            size.x = std::max(size.x, (child.position.x + NodeGraphContainer::Padding) * metrics.unit + childSize.x);
            if (GetSectionIndex(container, child.section) != index)
            {
                return;
            }
            size.y = std::max(size.y, (child.position.y + NodeGraphContainer::Padding) * metrics.unit + childSize.y);
        };
        if (!metrics.cache)
        {
            std::ranges::for_each(graph.nodes, include);
        }
        else if (const auto it = metrics.cache->children.find(container.id); it != metrics.cache->children.end())
        {
            for (const auto* child : it->second)
            {
                include(*child);
            }
        }
        return { std::round(size.x), std::round(size.y) };
    }

    math::Vec2 GetNodeGraphSectionSize(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                       const components::NodeGraphNode& container, const size_t index)
    {
        if (!metrics.cache)
        {
            return MeasureSection(graph, metrics, container, index);
        }
        if (const auto it = metrics.cache->sections.find(&container);
            it != metrics.cache->sections.end() && index < it->second.size() && it->second[index])
        {
            return *it->second[index];
        }
        const auto size = MeasureSection(graph, metrics, container, index);
        auto& sizes = metrics.cache->sections[&container];
        sizes.resize(std::max(sizes.size(), index + 1));
        sizes[index] = size;
        return size;
    }

    math::Vec2 GetNodeGraphSectionOrigin(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                         const components::NodeGraphNode& container, const size_t index)
    {
        const auto position = GetNodeGraphNodePosition(graph, metrics, container);
        float y = position.y + metrics.headerHeight;
        for (size_t i = 0; i < index; ++i)
        {
            y += GetNodeGraphSectionSize(graph, metrics, container, i).y + std::round(NodeGraphContainer::SectionGap * metrics.unit);
        }
        return { position.x + GetContainerColumn(metrics, container), y };
    }

    static math::Vec2 MeasureNode(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                  const components::NodeGraphNode& node)
    {
        if (node.reroute)
        {
            return { std::round(28.f * metrics.unit), std::round(16.f * metrics.unit) };
        }

        if (!node.sectionPins.empty())
        {
            float width = 0.f;
            float height = metrics.headerHeight + std::round(4.f * metrics.unit);
            for (size_t i = 0; i < node.sectionPins.size(); ++i)
            {
                const auto section = GetNodeGraphSectionSize(graph, metrics, node, i);
                width = std::max(width, section.x);
                height += section.y + (i > 0 ? std::round(NodeGraphContainer::SectionGap * metrics.unit) : 0.f);
            }
            return { GetContainerColumn(metrics, node) + width + std::round(NodeGraphContainer::ExitColumn * metrics.unit), height };
        }

        size_t characters = node.title.size();
        for (const auto& field : node.fields)
        {
            characters = std::max(characters, field.label.size() + field.value.size() + 3);
        }
        const size_t pinRows = std::max(node.inputs.size(), node.outputs.size());
        for (size_t i = 0; i < pinRows; ++i)
        {
            const size_t input = i < node.inputs.size() ? node.inputs[i].size() : 0;
            const size_t output = i >= node.outputs.size() ? 0 : i < node.outputLabels.size() ? node.outputLabels[i].size() : node.outputs[i].size();
            characters = std::max(characters, input + output + 4);
        }

        const float width = std::max({ 130.f * metrics.unit, static_cast<float>(characters + 2) * metrics.advance,
                                       node.width * metrics.unit });
        const float rows = static_cast<float>(node.fields.size() + pinRows);
        return { std::round(width), metrics.headerHeight + rows * metrics.rowHeight + std::round(4.f * metrics.unit) };
    }

    math::Vec2 GetNodeGraphNodeSize(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                    const components::NodeGraphNode& node)
    {
        if (!metrics.cache)
        {
            return MeasureNode(graph, metrics, node);
        }
        if (const auto it = metrics.cache->sizes.find(&node); it != metrics.cache->sizes.end())
        {
            return it->second;
        }
        const auto size = MeasureNode(graph, metrics, node);
        metrics.cache->sizes.emplace(&node, size);
        return size;
    }

    math::Vec2 GetNodeGraphPinPosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                       const components::NodeGraphNode& node, const int index, const bool output)
    {
        const auto position = GetNodeGraphNodePosition(graph, metrics, node);
        if (node.reroute)
        {
            const auto size = GetNodeGraphNodeSize(graph, metrics, node);
            return { position.x + size.x * 0.5f, position.y + size.y * 0.5f };
        }
        const float row = static_cast<float>(node.fields.size() + index) + 0.5f;
        return {
            position.x + (output ? GetNodeGraphNodeSize(graph, metrics, node).x : 0.f),
            position.y + metrics.headerHeight + row * metrics.rowHeight
        };
    }

    std::optional<math::Vec2> FindNodeGraphPin(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                               const int id, const std::string& pin, const bool output)
    {
        const auto* node = FindNodeGraphNode(graph, metrics, id);
        if (!node)
        {
            return std::nullopt;
        }
        if (output)
        {
            if (const auto section = std::ranges::find(node->sectionPins, pin); section != node->sectionPins.end())
            {
                const auto origin = GetNodeGraphSectionOrigin(graph, metrics, *node,
                                                              static_cast<size_t>(section - node->sectionPins.begin()));
                return math::Vec2(origin.x + std::round((NodeGraphContainer::StartLeft + NodeGraphContainer::StartWidth) * metrics.unit),
                                  origin.y + std::round((NodeGraphContainer::StartTop + NodeGraphContainer::StartHeight * 0.5f) * metrics.unit));
            }
        }
        if (output)
        {
            if (const auto data = std::ranges::find(node->startOutputs, pin); data != node->startOutputs.end())
            {
                const auto origin = GetNodeGraphSectionOrigin(graph, metrics, *node, 0);
                const float row = static_cast<float>(data - node->startOutputs.begin()) + 0.5f;
                return math::Vec2(origin.x + std::round((NodeGraphContainer::StartLeft + NodeGraphContainer::StartWidth) * metrics.unit),
                                  origin.y + std::round((NodeGraphContainer::StartTop + NodeGraphContainer::StartHeight) * metrics.unit) +
                                      row * metrics.rowHeight);
            }
        }
        const auto& pins = output ? node->outputs : node->inputs;
        const auto it = std::ranges::find(pins, pin);
        if (it == pins.end())
        {
            return std::nullopt;
        }
        return GetNodeGraphPinPosition(graph, metrics, *node, static_cast<int>(it - pins.begin()), output);
    }

    int GetNodeGraphDepth(const components::NodeGraphComponent& graph, const components::NodeGraphNode& node)
    {
        int depth = 0;
        for (const auto* parent = FindNode(graph, node.parent); parent && depth < static_cast<int>(graph.nodes.size());
             parent = FindNode(graph, parent->parent))
        {
            ++depth;
        }
        return depth;
    }

    bool IsNodeGraphWithin(const components::NodeGraphComponent& graph, const int node, const int container)
    {
        const auto* current = FindNode(graph, node);
        for (size_t i = 0; current && i <= graph.nodes.size(); ++i)
        {
            if (current->id == container)
            {
                return true;
            }
            current = FindNode(graph, current->parent);
        }
        return false;
    }

    std::vector<components::NodeGraphDropTarget> GetNodeGraphSections(const components::NodeGraphComponent& graph,
                                                                      const NodeGraphMetrics& source)
    {
        const auto metrics = CacheNodeGraphLayout(graph, source);
        std::vector<components::NodeGraphDropTarget> ret = {};
        for (const auto& node : graph.nodes)
        {
            for (size_t i = 0; i < node.sectionPins.size(); ++i)
            {
                const auto origin = GetNodeGraphSectionOrigin(graph, metrics, node, i);
                const auto size = GetNodeGraphSectionSize(graph, metrics, node, i);
                ret.push_back({ node.id, node.sectionPins[i], origin, { origin.x + size.x, origin.y + size.y },
                                GetNodeGraphDepth(graph, node) + 1 });
            }
        }
        return ret;
    }

    components::NodeGraphDropTarget FindNodeGraphSection(const std::vector<components::NodeGraphDropTarget>& sections,
                                                         const math::Vec2& point)
    {
        components::NodeGraphDropTarget ret = {};
        for (const auto& section : sections)
        {
            if (section.depth > ret.depth && point.x >= section.min.x && point.x < section.max.x &&
                point.y >= section.min.y && point.y < section.max.y)
            {
                ret = section;
            }
        }
        return ret;
    }

    bool IsNodeGraphScopeVisible(const components::NodeGraphComponent& graph, int parent, const std::string& section, const int node)
    {
        std::string current = section;
        const auto* target = FindNode(graph, node);
        for (size_t i = 0; target && i <= graph.nodes.size(); ++i)
        {
            if (parent == 0 || (target->parent == parent && target->section == current))
            {
                return true;
            }
            target = FindNode(graph, target->parent);
        }
        return false;
    }

    math::Vec2 GetNodeGraphCurvePoint(const math::Vec2& from, const math::Vec2& to, const float unit, const float t,
                                      const bool fromReroute, const bool toReroute)
    {
        const bool backwards = to.x < from.x;
        const float tangent = std::max((backwards ? 40.f : 10.f) * unit, std::abs(to.x - from.x) * 0.5f);
        const float pinTangent = backwards ? std::min(tangent, 120.f * unit) : tangent;
        const float leave = fromReroute ? (backwards ? -tangent : tangent) : pinTangent;
        const float arrive = toReroute ? (backwards ? -tangent : tangent) : pinTangent;
        const float u = 1.f - t;
        const float a = u * u * u, b = 3.f * u * u * t, c = 3.f * u * t * t, d = t * t * t;
        return math::Vec2(a * from.x + b * (from.x + leave) + c * (to.x - arrive) + d * to.x,
                          (a + b) * from.y + (c + d) * to.y);
    }
}
