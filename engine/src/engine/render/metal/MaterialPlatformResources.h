#pragma once
#include "engine/render/MaterialPlatformResources.h"
#include "engine/render/render_fwd.h"

#if METAL_RENDERER
#include "engine/render/metal/MTL_fwd.h"
#include "engine/render/Material.h"

namespace se::render::metal
{
    class MaterialPlatformResources : public render::MaterialPlatformResources
    {
    public:
        void Bind() override;
#if SPARK_EDITOR
        bool HasPipeline() const override { return m_RenderPipelineState != nullptr; }
        std::string GetCompileError() const override { return m_CompileError; }
#endif
        void CreatePlatformResources(const std::string& vert,
            const std::string& frag,
            const RenderState& rs,
            asset::texture::Format colorFormat,
            asset::texture::Format depthFormat) override;
        void DestroyPlatformResources() override;

    private:
#if SPARK_EDITOR
        std::string m_CompileError = {};
#endif
        void ApplyDepthStencil(const RenderState& rs) override;
        void ApplyBlendMode(BlendMode src, BlendMode dest) override;
        void ApplyCullMode(CullMode cull) override;

        RenderPipelineStatePtr m_RenderPipelineState = nullptr;
        MTLDepthStencilStatePtr m_DepthStencilState = nullptr;
    };
}
#endif
