#pragma once

#include "PreviewScene.h"

namespace se::render::preview
{
    void SubmitPreviewScene(PreviewScene& scene, size_t renderGroup);
    void RenderPreviewScene(PreviewScene& scene, const FrameBufferHandle& frameBuffer);
}
