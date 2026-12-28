#pragma once

#include "spark.h"
#include "engine/render/MaterialPlatformResources.h"

#if OPENGL_RENDERER

#include "GL/glew.h"
#include "engine/asset/shader/ast/Types.h"

namespace se::render
{
    class MaterialState;
}

namespace se::render::opengl
{
    class ShaderProgram
    {
    public:
        ShaderProgram(GLuint vertShader, GLuint fragShader, const MaterialState& material);
        ~ShaderProgram();
        ShaderProgram(const ShaderProgram&) = delete;
        ShaderProgram& operator=(const ShaderProgram&) = delete;

        GLuint GetID() const { return m_ID; }
        size_t GetUniformIndex(const std::string& name, asset::shader::ast::AstType type);
        GLuint GetTextureUnit(const std::string& name);
        void Bind(const std::vector<std::vector<uint8_t>>& uniformValues);

    private:
        struct Uniform
        {
            GLint location = -1;
            asset::shader::ast::AstType type = {};
            std::vector<uint8_t> value = {};
        };

        void BindSharedBindings(const MaterialState& material) const;
        static void Upload(const Uniform& uniform);

        GLuint m_ID = GL_INVALID_VALUE;
        std::vector<Uniform> m_Uniforms = {};
        std::unordered_map<std::string, size_t> m_UniformIndices = {};
        std::unordered_map<std::string, GLuint> m_TextureUnits = {};
    };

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

        const std::shared_ptr<ShaderProgram>& GetProgram(const MaterialState& material);

    private:
        void ApplyDepthStencil(const RenderState& rs) override;
        void ApplyBlendMode(BlendMode src, BlendMode dest) override;
        void ApplyCullMode(CullMode cull) override;

        GLuint m_VertexShader = GL_INVALID_VALUE;
        GLuint m_FragmentShader = GL_INVALID_VALUE;
        std::shared_ptr<ShaderProgram> m_Program = nullptr;
    };
}

#endif
