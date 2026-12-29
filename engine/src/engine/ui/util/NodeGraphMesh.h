#pragma once

#include "NodeGraphLayout.h"
#include "engine/render/MaterialInstance.h"

namespace se::ui::util
{
    void BuildNodeGraphMeshes(components::NodeGraphComponent& graph, const NodeGraphMetrics& metrics, const math::IntVec2& size);
    std::shared_ptr<render::MaterialInstance> CreateNodeGraphMaterial(const components::NodeGraphComponent& graph, bool isText, int pixelSize);
}
