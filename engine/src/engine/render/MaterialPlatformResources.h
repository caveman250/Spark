#pragma once

#include "RenderState.h"
#include "spark.h"
#include "VertexBuffer.h"
#include "engine/asset/texture/Format.h"

namespace se::render
{
    class MaterialPlatformResources
    {
    public:
        static std::shared_ptr<MaterialPlatformResources> Create();
        virtual ~MaterialPlatformResources() = default;
        virtual void Bind() = 0;
#if SPARK_EDITOR
        virtual bool HasPipeline() const { return true; }
        virtual std::string GetCompileError() const { return {}; }
#endif
        virtual void CreatePlatformResources(const std::string& vert,
            const std::string& frag,
            const RenderState& rs,
            asset::texture::Format colorFormat,
            asset::texture::Format depthFormat) = 0;
        virtual void DestroyPlatformResources() = 0;
        virtual void ApplyDepthStencil(const RenderState& rs) = 0;
        virtual void ApplyBlendMode(BlendMode src, BlendMode dest) = 0;
        virtual void ApplyCullMode(CullMode cull) = 0;
    };
}
