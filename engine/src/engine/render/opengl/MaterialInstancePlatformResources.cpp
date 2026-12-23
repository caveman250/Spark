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
    void MaterialInstancePlatformResources::Bind(const VertexBuffer&)
    {
        if (m_Scope == UniformScope::Shared)
        {
            BindShared();
            return;
        }

        glUseProgram(m_CompiledProgram);
        GL_CHECK_ERROR()

        for (size_t i = 0; i < m_Textures.size(); ++i)
        {
            switch (i)
            {
                case 0:
                    glActiveTexture(GL_TEXTURE0);
                    GL_CHECK_ERROR()
                    break;
                case 1:
                    glActiveTexture(GL_TEXTURE1);
                    GL_CHECK_ERROR()
                    break;
                case 2:
                    glActiveTexture(GL_TEXTURE2);
                    GL_CHECK_ERROR()
                    break;
                case 3:
                    glActiveTexture(GL_TEXTURE3);
                    GL_CHECK_ERROR()
                    break;
                case 4:
                    glActiveTexture(GL_TEXTURE4);
                    GL_CHECK_ERROR()
                    break;
                case 5:
                    glActiveTexture(GL_TEXTURE5);
                    GL_CHECK_ERROR()
                    break;
                case 6:
                    glActiveTexture(GL_TEXTURE6);
                    GL_CHECK_ERROR()
                    break;
                case 7:
                    glActiveTexture(GL_TEXTURE7);
                    GL_CHECK_ERROR()
                    break;
                case 8:
                    glActiveTexture(GL_TEXTURE8);
                    GL_CHECK_ERROR()
                    break;
                case 9:
                    glActiveTexture(GL_TEXTURE9);
                    GL_CHECK_ERROR()
                    break;
                case 10:
                    glActiveTexture(GL_TEXTURE10);
                    GL_CHECK_ERROR()
                    break;
            }

            m_Textures[i].second->Bind(i);
        }
    }

    void MaterialInstancePlatformResources::CreatePlatformResources(const MaterialState& material)
    {
        const auto materialResources = std::static_pointer_cast<MaterialPlatformResources>(material.GetPlatformResources());

        m_CompiledProgram = glCreateProgram();
        glAttachShader(m_CompiledProgram, materialResources->GetVertShader());
        GL_CHECK_ERROR()
        glAttachShader(m_CompiledProgram, materialResources->GetFragShader());
        GL_CHECK_ERROR()
        glLinkProgram(m_CompiledProgram);
        GL_CHECK_ERROR()

        // Check the program
        GLint result = GL_FALSE;
        int InfoLogLength;
        glGetProgramiv(m_CompiledProgram, GL_LINK_STATUS, &result);
        GL_CHECK_ERROR()
        glGetProgramiv(m_CompiledProgram, GL_INFO_LOG_LENGTH, &InfoLogLength);
        GL_CHECK_ERROR()
        if (InfoLogLength > 0)
        {
            std::vector<char> ProgramErrorMessage(InfoLogLength + 1);
            glGetProgramInfoLog(m_CompiledProgram, InfoLogLength, NULL, &ProgramErrorMessage[0]);
            GL_CHECK_ERROR()
            debug::Log::Error("{0}", &ProgramErrorMessage[0]);
        }

        glDetachShader(m_CompiledProgram, materialResources->GetVertShader());
        GL_CHECK_ERROR()
        glDetachShader(m_CompiledProgram, materialResources->GetFragShader());
        GL_CHECK_ERROR()

        if (m_Scope == UniformScope::Shared)
        {
            CreateSharedResources(material);
            glDeleteProgram(m_CompiledProgram);
            GL_CHECK_ERROR()
            m_CompiledProgram = GL_INVALID_VALUE;
        }
        else
        {
            BindSharedBindings(material);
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
            glGetUniformIndices(m_CompiledProgram, 1, &memberNamePtr, &index);
            GL_CHECK_ERROR()
            if (index == GL_INVALID_INDEX)
            {
                continue;
            }

            SharedMember member;
            glGetActiveUniformsiv(m_CompiledProgram, 1, &index, GL_UNIFORM_OFFSET, &member.offset);
            glGetActiveUniformsiv(m_CompiledProgram, 1, &index, GL_UNIFORM_ARRAY_STRIDE, &member.arrayStride);
            glGetActiveUniformsiv(m_CompiledProgram, 1, &index, GL_UNIFORM_MATRIX_STRIDE, &member.matrixStride);
            GL_CHECK_ERROR()
            m_SharedMembers[name] = member;
        }
        m_SharedTextures.assign(nextTextureSlot, nullptr);

        const GLuint block = glGetUniformBlockIndex(m_CompiledProgram, "SharedData");
        if (block != GL_INVALID_INDEX)
        {
            GLint size = 0;
            glGetActiveUniformBlockiv(m_CompiledProgram, block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
            m_SharedData.assign(size, 0);
            glGenBuffers(1, &m_SharedBuffer);
            glBindBuffer(GL_UNIFORM_BUFFER, m_SharedBuffer);
            glBufferData(GL_UNIFORM_BUFFER, size, nullptr, GL_DYNAMIC_DRAW);
            GL_CHECK_ERROR()
        }
    }

    void MaterialInstancePlatformResources::BindSharedBindings(const MaterialState& material) const
    {
        const GLuint block = glGetUniformBlockIndex(m_CompiledProgram, "SharedData");
        if (block != GL_INVALID_INDEX)
        {
            glUniformBlockBinding(m_CompiledProgram, block, asset::shader::ast::SharedUniformBinding);
            GL_CHECK_ERROR()
        }

        glUseProgram(m_CompiledProgram);
        GL_CHECK_ERROR()
        int unit = asset::shader::ast::SharedTextureSlotOffset;
        for (const auto& [name, uniform] : material.GetFragUniforms())
        {
            if (!uniform.shared || !asset::shader::ast::TypeUtil::IsSamplerType(uniform.var.type))
            {
                continue;
            }

            std::vector<GLint> units(std::max(uniform.var.arraySizeConstant, 1));
            for (auto& value : units)
            {
                value = unit++;
            }
            glUniform1iv(glGetUniformLocation(m_CompiledProgram, name.c_str()), static_cast<GLsizei>(units.size()), units.data());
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
                glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
                GL_CHECK_ERROR()
                m_SharedTextures[i]->Bind(unit);
            }
        }
    }

    void MaterialInstancePlatformResources::DestroyPlatformResources()
    {
        if (m_SharedBuffer)
        {
            glDeleteBuffers(1, &m_SharedBuffer);
            GL_CHECK_ERROR()
            m_SharedBuffer = 0;
        }

        if (m_CompiledProgram != GL_INVALID_VALUE)
        {
            glDeleteProgram(m_CompiledProgram);
            GL_CHECK_ERROR()
            m_CompiledProgram = GL_INVALID_VALUE;
        }
    }

    void MaterialInstancePlatformResources::SetUniformInternal(const std::string& name,
                                                                                   asset::shader::ast::AstType type,
                                                                                   int count,
                                                                                   const void* value,
                                                                                   const MaterialState& material)
    {
        if (m_Scope == UniformScope::Shared)
        {
            SetSharedUniform(name, type, count, value);
            return;
        }

        auto platformResources = std::static_pointer_cast<MaterialPlatformResources>(material.GetPlatformResources());


        glUseProgram(m_CompiledProgram);
        GL_CHECK_ERROR()
        GLuint uniformLoc = { };
        if (type != asset::shader::ast::AstType::Sampler2D)
        {
            uniformLoc = glGetUniformLocation(m_CompiledProgram, name.data());
            GL_CHECK_ERROR()
        }

        switch (type)
        {
            case asset::shader::ast::AstType::Int:
                glUniform1iv(uniformLoc, count, static_cast<const int*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::Float:
                glUniform1fv(uniformLoc, count, static_cast<const float*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::Vec2:
                glUniform2fv(uniformLoc, count, static_cast<const float*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::Vec3:
                glUniform3fv(uniformLoc, count, static_cast<const float*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::Vec4:
                glUniform4fv(uniformLoc, count, static_cast<const float*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::IVec2:
                glUniform2iv(uniformLoc, count, static_cast<const int*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::IVec3:
                glUniform3iv(uniformLoc, count, static_cast<const int*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::IVec4:
                glUniform4iv(uniformLoc, count, static_cast<const int*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::Mat3:
                glUniformMatrix3fv(uniformLoc, count, false, static_cast<const float*>(value));
                GL_CHECK_ERROR()
                break;
            case asset::shader::ast::AstType::Mat4:
                glUniformMatrix4fv(uniformLoc, count, false, static_cast<const float*>(value));
                GL_CHECK_ERROR()
                break;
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
                auto it = std::ranges::find_if(m_Textures, [name](const auto& kvp) { return kvp.first == name; });
                if (it != m_Textures.end())
                {
                    it->second = platformResource;
                }
                else
                {
                    m_Textures.push_back(std::make_pair(name, platformResource));
                }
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
                auto it = std::ranges::find_if(m_Textures, [name](const auto& kvp) { return kvp.first == name; });
                if (it != m_Textures.end())
                {
                    it->second = platformResource;
                }
                else
                {
                    m_Textures.push_back(std::make_pair(name, platformResource));
                }
                break;
            }
            default:
                debug::Log::Error("Material::SetUniform - Unhandled unfiorm type {}", asset::shader::ast::TypeUtil::TypeToGlsl(type));
                break;
        }
    }
}

#endif