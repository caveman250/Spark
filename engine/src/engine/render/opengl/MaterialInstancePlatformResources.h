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
    class MaterialInstancePlatformResources : public render::MaterialInstancePlatformResources
    {
    public:
        void Bind(const VertexBuffer& vb) override;
        void CreatePlatformResources(const MaterialState& material) override;
        void DestroyPlatformResources() override;
        void SetUniformInternal(const std::string& name,
            asset::shader::ast::AstType type,
            int count,
            const void* value,
            const MaterialState& material) override;

        GLuint GetProgramID() { return m_CompiledProgram; }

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
        void BindSharedBindings(const MaterialState& material) const;
        void SetSharedUniform(const std::string& name, asset::shader::ast::AstType type, int count, const void* value);
        void BindShared();

        std::map<std::string, SharedMember> m_SharedMembers;
        std::map<std::string, SharedTextureSlot> m_SharedTextureSlots;
        std::vector<std::shared_ptr<render::TextureResource>> m_SharedTextures;
        std::vector<uint8_t> m_SharedData;
        GLuint m_SharedBuffer = 0;
        bool m_SharedDataStale = false;
        std::vector<std::pair<std::string, std::shared_ptr<render::TextureResource>>> m_Textures;
        GLuint m_CompiledProgram = GL_INVALID_VALUE;
    };
}

#endif