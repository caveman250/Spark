#pragma once

#include "engine/asset/shader/graph/ShaderGraph.h"
#include "engine/ui/components/NodeGraphComponent.h"

namespace se::editor::ui::util
{
    void BuildShaderGraphView(const asset::shader::graph::ShaderGraph& shaderGraph, se::ui::components::NodeGraphComponent& view,
                              const std::string& function = {});
}
