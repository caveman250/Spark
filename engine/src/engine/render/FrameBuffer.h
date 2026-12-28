#pragma once

#include "spark.h"
#include "engine/asset/texture/Format.h"
#include "engine/math/math.h"

namespace se::asset
{
    class Texture;
}

namespace se::render
{
    class FrameBuffer
    {
    public:
        explicit FrameBuffer(asset::texture::Format colorFormat,
                             asset::texture::Format depthFormat,
                             const math::IntVec2& size,
                             const std::shared_ptr<asset::Texture>& depthTexture = nullptr,
                             size_t depthSlice = 0);
        virtual ~FrameBuffer() = default;
        static std::shared_ptr<FrameBuffer> CreateFrameBuffer(asset::texture::Format colorFormat,
                                                              asset::texture::Format depthFormat,
                                                              const math::IntVec2& size,
                                                              const std::shared_ptr<asset::Texture>& depthTexture = nullptr,
                                                              size_t depthSlice = 0);
        virtual void PreRender() = 0;
        virtual void Bind() = 0;
        virtual void UnBind() = 0;
        virtual void Commit() = 0;
        virtual void ReadPixels(std::vector<uint8_t>& outRgba) = 0;

        const math::IntVec2& GetSize() const { return m_Size; }

        const std::shared_ptr<asset::Texture>& GetColorTexture() const { return m_ColorTexture; }
        const std::shared_ptr<asset::Texture>& GetDepthTexture() const { return m_DepthTexture; }

    protected:
        math::IntVec2 m_Size;
        size_t m_DepthSlice = 0;

        std::shared_ptr<asset::Texture> m_ColorTexture = nullptr;
        std::shared_ptr<asset::Texture> m_DepthTexture = nullptr;
    };
}
