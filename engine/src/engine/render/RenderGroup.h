#pragma once

#include "spark.h"
#include "RenderCommand.h"
#include "FrameBuffer.h"

namespace se::render
{
    struct RenderViewport
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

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
        std::optional<RenderViewport> viewport = std::nullopt;
        Material* boundMaterial = {};
        int layer = 0;
        RenderStage stage = RenderStage::Main3D;
    };
}