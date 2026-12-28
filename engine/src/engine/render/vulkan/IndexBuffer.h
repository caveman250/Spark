#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "VulkanContext.h"
#include "engine/render/IndexBuffer.h"

namespace se::render::vulkan
{
    class IndexBuffer : public render::IndexBuffer
    {
    public:
        IndexBuffer(const asset::StaticMesh& mesh);
        ~IndexBuffer() override;

        void CreatePlatformResource() override;
        void Bind() override;

    private:
        Buffer m_Buffer = {};
    };
}

#endif
