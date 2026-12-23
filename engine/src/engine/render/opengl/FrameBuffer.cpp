#include "FrameBuffer.h"

#include "engine/Application.h"
#include "engine/asset/texture/Texture.h"
#include "engine/render/Renderer.h"
#include "engine/render/opengl/TextureResource.h"
#include "platform/IWindow.h"

#if OPENGL_RENDERER

namespace se::render
{
    std::shared_ptr<FrameBuffer> FrameBuffer::CreateFrameBuffer(asset::texture::Format colorFormat,
                                                                asset::texture::Format depthFormat,
                                                                const math::IntVec2& size,
                                                                const std::shared_ptr<asset::Texture>& depthTexture,
                                                                const size_t depthSlice)
    {
        return std::make_shared<opengl::FrameBuffer>(colorFormat, depthFormat, size, depthTexture, depthSlice);
    }
}

namespace se::render::opengl
{
    FrameBuffer::FrameBuffer(asset::texture::Format colorFormat,
                             asset::texture::Format depthFormat,
                             const math::IntVec2& size,
                             const std::shared_ptr<asset::Texture>& depthTexture,
                             const size_t depthSlice)
        : render::FrameBuffer(colorFormat, depthFormat, size, depthTexture, depthSlice)
    {
        glGenFramebuffers(1, &m_PlatformResource);
        glBindFramebuffer(GL_FRAMEBUFFER, m_PlatformResource);

        if (m_ColorTexture)
        {
            const auto& colorTextureResource = std::static_pointer_cast<TextureResource>(se::render::Renderer::Get<se::render::Renderer>()->Resolve(m_ColorTexture->GetPlatformResource()));
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTextureResource->GetGLID(), 0);
            GL_CHECK_ERROR()
        }

        if (m_DepthTexture)
        {
            const auto& depthTextureResource = std::static_pointer_cast<TextureResource>(se::render::Renderer::Get<se::render::Renderer>()->Resolve(m_DepthTexture->GetPlatformResource()));
            const GLenum depthTarget = depthTextureResource->IsCube()
                ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(m_DepthSlice)
                : GL_TEXTURE_2D;
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthTarget, depthTextureResource->GetGLID(), 0);
            GL_CHECK_ERROR()
        }
        if (!m_ColorTexture)
        {
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
        }

        [[maybe_unused]] auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        SPARK_ASSERT(status == GL_FRAMEBUFFER_COMPLETE);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    FrameBuffer::~FrameBuffer()
    {
        if (m_PlatformResource != GL_INVALID_VALUE)
        {
            glDeleteFramebuffers(1, &m_PlatformResource);
        }
    }

    void FrameBuffer::Bind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_PlatformResource);
        GL_CHECK_ERROR()

        glViewport(0, 0, m_Size.x, m_Size.y);
    }

    void FrameBuffer::UnBind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        GL_CHECK_ERROR()

        auto window = Application::Get()->GetWindow();
        glViewport(0, 0, window->GetWidth(), window->GetHeight());
    }

    void FrameBuffer::Commit()
    {
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            debug::Log::Error("ERROR::FRAMEBUFFER:: Framebuffer is not complete!");
    }
}

#endif