#include "SceneCapture.h"

#include "PreviewRenderUtil.h"

namespace se::render::preview
{
    std::shared_ptr<FrameBufferReadback> SceneCapture::Capture(PreviewScene& scene)
    {
        auto* renderer = Renderer::Get<Renderer>();
        if (!m_FrameBuffer)
        {
            m_FrameBuffer = renderer->CreateFrameBuffer(asset::texture::Format::BGRA8, asset::texture::Format::Depth32, m_Size);
        }

        RenderPreviewScene(scene, m_FrameBuffer);
        return renderer->ReadFrameBuffer(m_FrameBuffer);
    }
}
