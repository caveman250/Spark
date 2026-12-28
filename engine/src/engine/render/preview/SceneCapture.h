#pragma once

#include "PreviewScene.h"
#include "engine/render/Renderer.h"

namespace se::render::preview
{
    class SceneCapture
    {
    public:
        explicit SceneCapture(const math::IntVec2& size) : m_Size(size) {}

        std::shared_ptr<FrameBufferReadback> Capture(PreviewScene& scene);

    private:
        math::IntVec2 m_Size = {};
        FrameBufferHandle m_FrameBuffer = {};
    };
}
