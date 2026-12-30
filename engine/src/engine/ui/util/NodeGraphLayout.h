#pragma once

#include "engine/ui/components/NodeGraphComponent.h"

namespace se::ui::util
{
    struct NodeGraphContainer
    {
        static constexpr float PinColumn = 100.f;
        static constexpr float ExitColumn = 70.f;
        static constexpr float HeaderHeight = 24.f;
        static constexpr float SectionGap = 8.f;
        static constexpr float MinWidth = 340.f;
        static constexpr float MinHeight = 110.f;
        static constexpr float Padding = 40.f;
        static constexpr float StartLeft = 10.f;
        static constexpr float ContentTop = 12.f;
        static constexpr float StartTop = 32.f;
        static constexpr float StartWidth = 80.f;
        static constexpr float StartHeight = 30.f;
    };

    struct NodeGraphLayoutCache
    {
        std::unordered_map<int, const components::NodeGraphNode*> nodes = {};
        std::unordered_map<int, std::vector<const components::NodeGraphNode*>> children = {};
        std::unordered_map<const components::NodeGraphNode*, math::Vec2> positions = {};
        std::unordered_map<const components::NodeGraphNode*, math::Vec2> sizes = {};
        std::unordered_map<const components::NodeGraphNode*, std::vector<std::optional<math::Vec2>>> sections = {};
    };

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
        std::shared_ptr<NodeGraphLayoutCache> cache = nullptr;
    };

    std::optional<NodeGraphMetrics> GetNodeGraphMetrics(const components::NodeGraphComponent& graph);
    // The returned metrics are only valid while the graph's nodes are unchanged.
    NodeGraphMetrics CacheNodeGraphLayout(const components::NodeGraphComponent& graph, NodeGraphMetrics metrics);
    const components::NodeGraphNode* FindNodeGraphNode(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics, int id);
    math::Vec2 GetNodeGraphNodePosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const components::NodeGraphNode& node);
    math::Vec2 GetNodeGraphNodeSize(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                    const components::NodeGraphNode& node);
    math::Vec2 GetNodeGraphSectionOrigin(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                         const components::NodeGraphNode& container, size_t index);
    math::Vec2 GetNodeGraphSectionSize(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                       const components::NodeGraphNode& container, size_t index);
    math::Vec2 GetNodeGraphParentOrigin(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                        const components::NodeGraphNode& node);
    math::Vec2 GetNodeGraphPinPosition(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics,
                                       const components::NodeGraphNode& node, int index, bool output);
    std::optional<math::Vec2> FindNodeGraphPin(const components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics, int node,
                                               const std::string& pin, bool output);
    int GetNodeGraphDepth(const components::NodeGraphComponent& graph, const components::NodeGraphNode& node);
    bool IsNodeGraphWithin(const components::NodeGraphComponent& graph, int node, int container);
    std::vector<components::NodeGraphDropTarget> GetNodeGraphSections(const components::NodeGraphComponent& graph,
                                                                      const NodeGraphMetrics& metrics);
    components::NodeGraphDropTarget FindNodeGraphSection(const std::vector<components::NodeGraphDropTarget>& sections,
                                                         const math::Vec2& point);
    bool IsNodeGraphScopeVisible(const components::NodeGraphComponent& graph, int parent, const std::string& section, int node);
    math::Vec2 GetNodeGraphCurvePoint(const math::Vec2& from, const math::Vec2& to, float unit, float t, bool fromReroute,
                                      bool toReroute);
}
