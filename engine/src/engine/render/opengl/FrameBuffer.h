#pragma once

#include "spark.h"
#include "engine/render/FrameBuffer.h"
#include "GL_fwd.h"

#if OPENGL_RENDERER

namespace se::asset
{
    class Texture;
}

namespace se::render::opengl
{
    class FrameBuffer : public render::FrameBuffer
    {
    public:
        FrameBuffer(asset::texture::Format colorFormat,
                    asset::texture::Format depthFormat,
                    const math::IntVec2& size,
                    const std::shared_ptr<asset::Texture>& depthTexture = nullptr,
                    size_t depthSlice = 0);
        ~FrameBuffer() override;
    private:
        void PreRender() override;
        void Bind() override;
        void UnBind() override;
        void Commit() override;
        void ReadPixels(std::vector<uint8_t>& outRgba) override;

        void CreatePlatformResource();

        GLuint m_PlatformResource = GL_INVALID_VALUE;
    };
}

#endif
