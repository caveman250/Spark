#pragma once

#include "spark.h"
#include "engine/render/MaterialPlatformResources.h"

#if OPENGL_RENDERER

#include "GL/glew.h"

namespace se::render::opengl
{
    class MaterialPlatformResources : public render::MaterialPlatformResources
    {
    public:
        void Bind() override;
        void CreatePlatformResources(const std::string& vert,
            const std::string& frag,
            const RenderState& rs,
            asset::texture::Format colorFormat,
            asset::texture::Format depthFormat) override;
        void DestroyPlatformResources() override;

        GLuint GetVertShader() { return m_VertexShader; }
        GLuint GetFragShader() { return m_FragmentShader; }

    private:
        void ApplyDepthStencil(const RenderState& rs) override;
        void ApplyBlendMode(BlendMode src, BlendMode dest) override;
        void ApplyCullMode(CullMode cull) override;

        GLuint m_VertexShader = GL_INVALID_VALUE;
        GLuint m_FragmentShader = GL_INVALID_VALUE;
    };
}

#endif
