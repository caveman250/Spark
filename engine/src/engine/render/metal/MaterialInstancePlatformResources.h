#pragma once


#include "engine/render/MaterialInstancePlatformResources.h"
#include "engine/render/render_fwd.h"
#include "MTL_fwd.h"
#if METAL_RENDERER

namespace se::render
{
    class MaterialState;
    class TextureResource;
}

namespace se::render::metal
{
    class MaterialInstancePlatformResources : public render::MaterialInstancePlatformResources
    {
    public:
        void Bind(const render::VertexBuffer& vb) override;
        void CreatePlatformResources(const MaterialState& material) override;
        void DestroyPlatformResources() override;
        void SetUniformInternal(const std::string& name,
            asset::shader::ast::AstType type,
            int count,
            const void* value,
            const MaterialState& material) override;

    private:
        static constexpr size_t FrameCount = 2;

        struct TextureSlot
        {
            size_t first = 0;
            size_t count = 1;
            bool depth = false;
            bool cube = false;
        };

        std::unordered_map<std::string, TextureSlot> m_TextureSlots;
        std::vector<std::shared_ptr<render::TextureResource>> m_BoundTextures;
        std::vector<bool> m_BoundTextureIsDepth;

        bool m_VertexUniformsStale[FrameCount] = {};
        size_t m_VertexUniformsSize = 0;
        std::unordered_map<std::string, size_t> m_VertexUniformOffsets;
        uint8_t* m_VertexUniformBufferCpu = nullptr;
        MTLBufferPtr m_VertexUniformBufferGpu[FrameCount] = {};

        bool m_FragmentUniformsStale[FrameCount] = {};
        size_t m_FragmentUniformsSize = 0;
        std::unordered_map<std::string, size_t> m_FragmentUniformOffsets;
        uint8_t* m_FragmentUniformBufferCpu = nullptr;
        MTLBufferPtr m_FragmentUniformBufferGpu[FrameCount] = {};
    };
}

#endif