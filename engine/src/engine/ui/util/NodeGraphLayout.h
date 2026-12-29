#pragma once

#include "engine/ui/components/NodeGraphComponent.h"

namespace se::ui::util
{
    struct NodeGraphMetrics
    {
        int pixelSize = 0;
        int textSize = 0;
        float unit = 1.f;
        float scale = 1.f;
        float advance = 0.f;
        float lineHeight = 0.f;
        float headerHeight = 0.f;
        float rowHeight = 0.f;
    };

    std::optional<NodeGraphMetrics> GetNodeGraphMetrics(const components::NodeGraphComponent& graph);
    math::Vec2 GetNodeGraphNodePosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const components::NodeGraphNode& node);
    math::Vec2 GetNodeGraphNodeSize(const NodeGraphMetrics& metrics, const components::NodeGraphNode& node);
    math::Vec2 GetNodeGraphPinPosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                       const components::NodeGraphNode& node, int index, bool output);
    math::Vec2 GetNodeGraphCurvePoint(const math::Vec2& from, const math::Vec2& to, float unit, float t, bool fromReroute,
                                      bool toReroute);
}
