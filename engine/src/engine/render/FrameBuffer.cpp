#include "FrameBuffer.h"
#include "engine/asset/texture/Texture.h"

namespace se::render
{
    FrameBuffer::FrameBuffer(asset::texture::Format colorFormat, asset::texture::Format depthFormat, const math::IntVec2& size)
        : m_Size(size)
    {
#if SPARK_PLATFORM_MAC
        if (colorFormat != asset::texture::Format::None)
        {
            m_ColorTexture = asset::Texture::Create(size.x, size.y, colorFormat, asset::texture::Usage::Read_RenderTarget);
        }
#else
        if (colorFormat != asset::texture::Format::None)
        {
            m_ColorTexture = asset::Texture::Create(size.x, size.y, colorFormat, asset::texture::Usage::Read_RenderTarget);
        }
#endif
        if (depthFormat != asset::texture::Format::None)
        {
            m_DepthTexture = asset::Texture::Create(size.x, size.y, depthFormat, asset::texture::Usage::Read_RenderTarget);
        }
    }
}
