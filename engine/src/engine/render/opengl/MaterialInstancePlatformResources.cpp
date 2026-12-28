#include "MaterialInstancePlatformResources.h"
#include "GL_fwd.h"
#include "MaterialPlatformResources.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/asset/shader/ast/SharedBindings.h"
#include "engine/render/MaterialState.h"
#include "engine/render/Renderer.h"
#include "engine/asset/AssetReference.h"
#include "engine/render/Renderer.h"
#include "engine/render/TextureResource.h"

#if OPENGL_RENDERER

namespace se::render
{
    std::shared_ptr<MaterialInstancePlatformResources> MaterialInstancePlatformResources::Create(const MaterialState& material, const UniformScope scope)
    {
        auto platformResources = std::make_shared<opengl::MaterialInstancePlatformResources>();
        platformResources->m_Scope = scope;
        platformResources->CreatePlatformResources(material);
        return platformResources;
    }
}

namespace se::render::opengl
{
    void MaterialInstancePlatformResources::Bind(const render::VertexBuffer&)
    {
        if (m_Scope == UniformScope::Shared)
        {
            BindShared();
            return;
        }

        m_Program->Bind(m_UniformValues);

        for (const auto& [unit, texture] : m_Textures)
        {
            texture->Bind(unit);
        }
    }

    void MaterialInstancePlatformResources::CreatePlatformResources(const MaterialState& material)
    {
        const auto materialResources = std::static_pointer_cast<MaterialPlatformResources>(material.GetPlatformResources());

        m_Program = materialResources->GetProgram(material);

        if (m_Scope == UniformScope::Shared)
        {
            CreateSharedResources(material);
            m_Program.reset();
        }
    }

    void MaterialInstancePlatformResources::CreateSharedResources(const MaterialState& material)
    {
        size_t nextTextureSlot = 0;
        for (const auto& [name, uniform] : material.GetFragUniforms())
        {
            if (!uniform.shared)
            {
                continue;
            }

            const bool isArray = uniform.var.arraySizeConstant > 0;
            if (asset::shader::ast::TypeUtil::IsSamplerType(uniform.var.type))
            {
                const size_t count = isArray ? static_cast<size_t>(uniform.var.arraySizeConstant) : 1;
                m_SharedTextureSlots[name] = { nextTextureSlot, count };
                nextTextureSlot += count;
                continue;
            }

            const std::string memberName = isArray ? name + "[0]" : name;
            const char* memberNamePtr = memberName.c_str();
            GLuint index = GL_INVALID_INDEX;
            glGetUniformIndices(m_Program->GetID(), 1, &memberNamePtr, &index);
            GL_CHECK_ERROR()
            if (index == GL_INVALID_INDEX)
            {
                continue;
            }

            SharedMember member;
            glGetActiveUniformsiv(m_Program->GetID(), 1, &index, GL_UNIFORM_OFFSET, &member.offset);
            glGetActiveUniformsiv(m_Program->GetID(), 1, &index, GL_UNIFORM_ARRAY_STRIDE, &member.arrayStride);
            glGetActiveUniformsiv(m_Program->GetID(), 1, &index, GL_UNIFORM_MATRIX_STRIDE, &member.matrixStride);
            GL_CHECK_ERROR()
            m_SharedMembers[name] = member;
        }
        m_SharedTextures.assign(nextTextureSlot, nullptr);

        const GLuint block = glGetUniformBlockIndex(m_Program->GetID(), "SharedData");
        if (block != GL_INVALID_INDEX)
        {
            GLint size = 0;
            glGetActiveUniformBlockiv(m_Program->GetID(), block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
            m_SharedData.assign(size, 0);
            glGenBuffers(1, &m_SharedBuffer);
            glBindBuffer(GL_UNIFORM_BUFFER, m_SharedBuffer);
            glBufferData(GL_UNIFORM_BUFFER, size, nullptr, GL_DYNAMIC_DRAW);
            GL_CHECK_ERROR()
        }
    }

    void MaterialInstancePlatformResources::SetSharedUniform(const std::string& name,
                                                             const asset::shader::ast::AstType type,
                                                             const int count,
                                                             const void* value)
    {
        if (const auto slot = m_SharedTextureSlots.find(name); slot != m_SharedTextureSlots.end())
        {
            const auto* textures = static_cast<const std::shared_ptr<asset::Texture>*>(value);
            for (size_t i = 0; i < static_cast<size_t>(count) && i < slot->second.count; ++i)
            {
                m_SharedTextures[slot->second.first + i] = textures[i]
                    ? Renderer::Get<Renderer>()->Resolve(textures[i]->GetPlatformResource())
                    : nullptr;
            }
            return;
        }

        const auto member = m_SharedMembers.find(name);
        if (member == m_SharedMembers.end())
        {
            return;
        }

        const size_t typeSize = asset::shader::ast::TypeUtil::GetTypeSize(type);
        const auto* source = static_cast<const uint8_t*>(value);
        for (int i = 0; i < count; ++i)
        {
            uint8_t* dest = m_SharedData.data() + member->second.offset + member->second.arrayStride * i;
            if (type == asset::shader::ast::AstType::Mat3)
            {
                for (int column = 0; column < 3; ++column)
                {
                    memcpy(dest + member->second.matrixStride * column, source + typeSize * i + sizeof(math::Vec3) * column, sizeof(math::Vec3));
                }
            }
            else
            {
                memcpy(dest, source + typeSize * i, typeSize);
            }
        }
        m_SharedDataStale = true;
    }

    void MaterialInstancePlatformResources::BindShared()
    {
        if (m_SharedBuffer)
        {
            glBindBufferBase(GL_UNIFORM_BUFFER, asset::shader::ast::SharedUniformBinding, m_SharedBuffer);
            GL_CHECK_ERROR()
            if (m_SharedDataStale)
            {
                glBufferSubData(GL_UNIFORM_BUFFER, 0, m_SharedData.size(), m_SharedData.data());
                GL_CHECK_ERROR()
                m_SharedDataStale = false;
            }
        }

        for (size_t i = 0; i < m_SharedTextures.size(); ++i)
        {
            if (m_SharedTextures[i])
            {
                const size_t unit = asset::shader::ast::SharedTextureSlotOffset + i;
                m_SharedTextures[i]->Bind(unit);
            }
        }
    }

    void MaterialInstancePlatformResources::SetTexture(const std::string& name,
                                                       const std::shared_ptr<render::TextureResource>& texture)
    {
        const GLuint unit = m_Program->GetTextureUnit(name);
        const auto it = std::ranges::find_if(m_Textures, [unit](const auto& kvp) { return kvp.first == unit; });
        if (it != m_Textures.end())
        {
            it->second = texture;
            return;
        }
        m_Textures.emplace_back(unit, texture);
    }

    void MaterialInstancePlatformResources::DestroyPlatformResources()
    {
        if (m_SharedBuffer)
        {
            glDeleteBuffers(1, &m_SharedBuffer);
            GL_CHECK_ERROR()
            m_SharedBuffer = 0;
        }

        m_Program.reset();
        m_UniformValues.clear();
        m_Textures.clear();
    }

    void MaterialInstancePlatformResources::SetUniformInternal(const std::string& name,
                                                                                   asset::shader::ast::AstType type,
                                                                                   int count,
                                                                                   const void* value,
                                                                                   const MaterialState&)
    {
        if (m_Scope == UniformScope::Shared)
        {
            SetSharedUniform(name, type, count, value);
            return;
        }

        switch (type)
        {
            case asset::shader::ast::AstType::Int:
            case asset::shader::ast::AstType::Float:
            case asset::shader::ast::AstType::Vec2:
            case asset::shader::ast::AstType::Vec3:
            case asset::shader::ast::AstType::Vec4:
            case asset::shader::ast::AstType::IVec2:
            case asset::shader::ast::AstType::IVec3:
            case asset::shader::ast::AstType::IVec4:
            case asset::shader::ast::AstType::Mat3:
            case asset::shader::ast::AstType::Mat4:
            {
                const size_t index = m_Program->GetUniformIndex(name, type);
                if (index >= m_UniformValues.size())
                {
                    m_UniformValues.resize(index + 1);
                }
                const auto* bytes = static_cast<const uint8_t*>(value);
                m_UniformValues[index].assign(bytes, bytes + asset::shader::ast::TypeUtil::GetTypeSize(type) * count);
                break;
            }
            case asset::shader::ast::AstType::Sampler2D:
            {
                SPARK_PROFILE_BEGIN_BLOCK("asset::shader::ast::AstType::Sampler2D");
                SPARK_ASSERT(count == 1, "Setting arrays of texture uniforms not supported.");
                const auto& texture = *reinterpret_cast<const std::shared_ptr<asset::Texture>*>(value);
                if (!texture)
                {
                    debug::Log::Error("Material::SetUniform - Unset texture reference: {}!", name);
                    return;
                }
                const auto platformResource = Renderer::Get<Renderer>()->Resolve(texture->GetPlatformResource());
                SetTexture(name, platformResource);
                break;
            }
            case asset::shader::ast::AstType::Sampler2DReference:
            {
                SPARK_PROFILE_BEGIN_BLOCK("asset::shader::ast::AstType::Sampler2DReference");
                SPARK_ASSERT(count == 1, "Setting arrays of texture uniforms not supported.");
                const auto* texture = reinterpret_cast<const asset::AssetReference<asset::Texture>*>(value);
                if (!texture->IsSet())
                {
                    debug::Log::Error("Material::SetUniform - Unset texture reference: {}!", name);
                    return;
                }
                const auto platformResource = Renderer::Get<Renderer>()->Resolve(texture->GetAsset()->GetPlatformResource());
                SetTexture(name, platformResource);
                break;
            }
            default:
                debug::Log::Error("Material::SetUniform - Unhandled unfiorm type {}", asset::shader::ast::TypeUtil::TypeToGlsl(type));
                break;
        }
    }
}

#endif