#pragma once


#include "engine/render/MaterialInstancePlatformResources.h"
#include "engine/render/render_fwd.h"

#if OPENGL_RENDERER

#include "GL/glew.h"

namespace se::render
{
    class MaterialState;
    class TextureResource;
}

namespace se::render::opengl
{
    class ShaderProgram;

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
        struct SharedMember
        {
            GLint offset = 0;
            GLint arrayStride = 0;
            GLint matrixStride = 0;
        };

        struct SharedTextureSlot
        {
            size_t first = 0;
            size_t count = 0;
        };

        void CreateSharedResources(const MaterialState& material);
        void SetSharedUniform(const std::string& name, asset::shader::ast::AstType type, int count, const void* value);
        void BindShared();
        void SetTexture(const std::string& name, const std::shared_ptr<render::TextureResource>& texture);

        std::map<std::string, SharedMember> m_SharedMembers;
        std::map<std::string, SharedTextureSlot> m_SharedTextureSlots;
        std::vector<std::shared_ptr<render::TextureResource>> m_SharedTextures;
        std::vector<uint8_t> m_SharedData;
        GLuint m_SharedBuffer = 0;
        bool m_SharedDataStale = false;
        std::vector<std::pair<GLuint, std::shared_ptr<render::TextureResource>>> m_Textures;
        std::vector<std::vector<uint8_t>> m_UniformValues;
        std::shared_ptr<ShaderProgram> m_Program;
    };
}

#endif