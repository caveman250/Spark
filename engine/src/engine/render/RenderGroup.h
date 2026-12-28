#pragma once

#include "spark.h"
#include "RenderCommand.h"
#include "ResourceHandle.h"

namespace se::render
{
    struct RenderViewport
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    class MaterialState;
    class MaterialInstancePlatformResources;
    enum class RenderStage
    {
        Shadows,
        Main3D,
        UI
    };

    struct RenderGroup
    {
        std::vector<commands::RenderCommand*> renderCommands = {};
        FrameBufferHandle frameBuffer = {};
        std::optional<RenderViewport> viewport = std::nullopt;
        MaterialState* boundMaterial = {};
        const MaterialInstancePlatformResources* boundSharedUniforms = {};
        int layer = 0;
        int lightSetupIndex = -1;
        RenderStage stage = RenderStage::Main3D;
    };
}