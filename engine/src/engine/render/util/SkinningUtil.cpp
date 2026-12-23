#include "SkinningUtil.h"

#include "engine/render/Material.h"
#include "engine/asset/shader/ast/InputPortNode.h"

namespace se::render::util
{
    bool MaterialUsesSkinning(Material& material)
    {
        for (const auto& shader : material.GetVertShaders())
        {
            for (const auto& port : shader.GetAsset()->GetInputPorts() | std::views::values)
            {
                if (port->GetPortName() == "VertexBoneIndices")
                {
                    return true;
                }
            }
        }
        return false;
    }
}
