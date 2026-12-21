#pragma once

#include "spark.h"
#include "RenderCommand.h"
#include "FrameBuffer.h"

namespace se::render
{
    class Material;
    enum class RenderStage
    {
        Shadows,
        Main3D,
        UI
    };

    struct RenderGroup
    {
        std::vector<commands::RenderCommand*> renderCommands = {};
        std::shared_ptr<FrameBuffer> frameBuffer = nullptr;
        Material* boundMaterial = {};
        int layer = 0;
        RenderStage stage = RenderStage::Main3D;
    };
}