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

    math::Vec2 GetNodeGraphNodePosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const components::NodeGraphNode& node)
    {
        return { std::round(node.position.x * metrics.unit + graph.pan.x), std::round(node.position.y * metrics.unit + graph.pan.y) };
    }

    math::Vec2 GetNodeGraphNodeSize(const NodeGraphMetrics& metrics, const components::NodeGraphNode& node)
    {
        if (node.reroute)
        {
            return { std::round(28.f * metrics.unit), std::round(16.f * metrics.unit) };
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

        const float width = std::max(130.f * metrics.unit, static_cast<float>(characters + 2) * metrics.advance);
        const float rows = static_cast<float>(node.fields.size() + pinRows);
        return { std::round(width), metrics.headerHeight + rows * metrics.rowHeight + std::round(4.f * metrics.unit) };
    }

    math::Vec2 GetNodeGraphPinPosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                       const components::NodeGraphNode& node, const int index, const bool output)
    {
        const auto position = GetNodeGraphNodePosition(graph, metrics, node);
        if (node.reroute)
        {
            const auto size = GetNodeGraphNodeSize(metrics, node);
            return { position.x + size.x * 0.5f, position.y + size.y * 0.5f };
        }
        const float row = static_cast<float>(node.fields.size() + index) + 0.5f;
        return {
            position.x + (output ? GetNodeGraphNodeSize(metrics, node).x : 0.f),
            position.y + metrics.headerHeight + row * metrics.rowHeight
        };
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
