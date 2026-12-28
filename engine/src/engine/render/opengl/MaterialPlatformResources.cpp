#include "MaterialPlatformResources.h"
#include "DeferredOpenGLOperations.h"
#include "GL_fwd.h"
#include "engine/asset/shader/ast/SharedBindings.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/render/MaterialState.h"

#if OPENGL_RENDERER

namespace se::render
{
	std::shared_ptr<MaterialPlatformResources> MaterialPlatformResources::Create()
	{
		return std::make_shared<opengl::MaterialPlatformResources>();
	}
}

namespace se::render::opengl
{
    ShaderProgram::ShaderProgram(const GLuint vertShader, const GLuint fragShader, const MaterialState& material)
    {
        SPARK_PROFILE_FUNCTION();
        m_ID = glCreateProgram();
        glAttachShader(m_ID, vertShader);
        GL_CHECK_ERROR()
        glAttachShader(m_ID, fragShader);
        GL_CHECK_ERROR()
        glLinkProgram(m_ID);
        GL_CHECK_ERROR()

        // Check the program
        int infoLogLength = 0;
        glGetProgramiv(m_ID, GL_INFO_LOG_LENGTH, &infoLogLength);
        GL_CHECK_ERROR()
        if (infoLogLength > 0)
        {
            std::vector<char> errorMessage(infoLogLength + 1);
            glGetProgramInfoLog(m_ID, infoLogLength, nullptr, errorMessage.data());
            GL_CHECK_ERROR()
            debug::Log::Error("{0}", errorMessage.data());
        }

        glDetachShader(m_ID, vertShader);
        GL_CHECK_ERROR()
        glDetachShader(m_ID, fragShader);
        GL_CHECK_ERROR()

        BindSharedBindings(material);
    }

    ShaderProgram::~ShaderProgram()
    {
        DeferredOpenGLOperations::Get()->RunOrDefer([id = m_ID]()
        {
            glDeleteProgram(id);
            GL_CHECK_ERROR()
        });
    }

    size_t ShaderProgram::GetUniformIndex(const std::string& name, const asset::shader::ast::AstType type)
    {
        const auto [it, inserted] = m_UniformIndices.try_emplace(name, m_Uniforms.size());
        if (inserted)
        {
            auto& uniform = m_Uniforms.emplace_back();
            uniform.location = glGetUniformLocation(m_ID, name.c_str());
            uniform.type = type;
            GL_CHECK_ERROR()
        }
        return it->second;
    }

    GLuint ShaderProgram::GetTextureUnit(const std::string& name)
    {
        const auto [it, inserted] = m_TextureUnits.try_emplace(name, static_cast<GLuint>(m_TextureUnits.size()));
        if (inserted)
        {
            SPARK_ASSERT(it->second < asset::shader::ast::SharedTextureSlotOffset, "Too many textures in material.");
            glProgramUniform1i(m_ID, glGetUniformLocation(m_ID, name.c_str()), static_cast<GLint>(it->second));
            GL_CHECK_ERROR()
        }
        return it->second;
    }

    void ShaderProgram::Bind(const std::vector<std::vector<uint8_t>>& uniformValues)
    {
        glUseProgram(m_ID);
        GL_CHECK_ERROR()

        for (size_t i = 0; i < m_Uniforms.size(); ++i)
        {
            auto& uniform = m_Uniforms[i];
            if (uniform.location == -1)
            {
                continue;
            }

            if (i < uniformValues.size() && !uniformValues[i].empty())
            {
                if (uniform.value != uniformValues[i])
                {
                    uniform.value = uniformValues[i];
                    Upload(uniform);
                }
            }
            else if (std::ranges::any_of(uniform.value, [](const uint8_t byte) { return byte != 0; }))
            {
                std::ranges::fill(uniform.value, uint8_t(0));
                Upload(uniform);
            }
        }
    }

    void ShaderProgram::Upload(const Uniform& uniform)
    {
        using asset::shader::ast::AstType;
        const auto count = static_cast<GLsizei>(uniform.value.size() / asset::shader::ast::TypeUtil::GetTypeSize(uniform.type));
        const auto* floats = reinterpret_cast<const GLfloat*>(uniform.value.data());
        const auto* ints = reinterpret_cast<const GLint*>(uniform.value.data());
        switch (uniform.type)
        {
            case AstType::Int:
                glUniform1iv(uniform.location, count, ints);
                break;
            case AstType::Float:
                glUniform1fv(uniform.location, count, floats);
                break;
            case AstType::Vec2:
                glUniform2fv(uniform.location, count, floats);
                break;
            case AstType::Vec3:
                glUniform3fv(uniform.location, count, floats);
                break;
            case AstType::Vec4:
                glUniform4fv(uniform.location, count, floats);
                break;
            case AstType::IVec2:
                glUniform2iv(uniform.location, count, ints);
                break;
            case AstType::IVec3:
                glUniform3iv(uniform.location, count, ints);
                break;
            case AstType::IVec4:
                glUniform4iv(uniform.location, count, ints);
                break;
            case AstType::Mat3:
                glUniformMatrix3fv(uniform.location, count, false, floats);
                break;
            case AstType::Mat4:
                glUniformMatrix4fv(uniform.location, count, false, floats);
                break;
            default:
                SPARK_ASSERT(false);
                break;
        }
        GL_CHECK_ERROR()
    }

    void ShaderProgram::BindSharedBindings(const MaterialState& material) const
    {
        const GLuint block = glGetUniformBlockIndex(m_ID, "SharedData");
        if (block != GL_INVALID_INDEX)
        {
            glUniformBlockBinding(m_ID, block, asset::shader::ast::SharedUniformBinding);
            GL_CHECK_ERROR()
        }

        glUseProgram(m_ID);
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
            glUniform1iv(glGetUniformLocation(m_ID, name.c_str()), static_cast<GLsizei>(units.size()), units.data());
            GL_CHECK_ERROR()
        }
    }

    const std::shared_ptr<ShaderProgram>& MaterialPlatformResources::GetProgram(const MaterialState& material)
    {
        if (!m_Program)
        {
            m_Program = std::make_shared<ShaderProgram>(m_VertexShader, m_FragmentShader, material);
        }
        return m_Program;
    }

    void MaterialPlatformResources::Bind()
    {

    }

    void MaterialPlatformResources::CreatePlatformResources(const std::string& vert,
                                                            const std::string& frag,
                                                            [[maybe_unused]] const RenderState& rs,
                                                            asset::texture::Format,
                                                            asset::texture::Format)
    {
        m_VertexShader = glCreateShader(GL_VERTEX_SHADER);
        GL_CHECK_ERROR()
        m_FragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
        GL_CHECK_ERROR()

        char const *VertexSourcePointer = vert.c_str();
        glShaderSource(m_VertexShader, 1, &VertexSourcePointer, NULL);
        GL_CHECK_ERROR()
        glCompileShader(m_VertexShader);
        GL_CHECK_ERROR()

        GLint result = GL_FALSE;
        int InfoLogLength;
        glGetShaderiv(m_VertexShader, GL_COMPILE_STATUS, &result);
        GL_CHECK_ERROR()
        glGetShaderiv(m_VertexShader, GL_INFO_LOG_LENGTH, &InfoLogLength);
        GL_CHECK_ERROR()
        if (InfoLogLength > 0)
        {
            std::vector<char> VertexShaderErrorMessage(InfoLogLength + 1);
            glGetShaderInfoLog(m_VertexShader, InfoLogLength, NULL, &VertexShaderErrorMessage[0]);
            GL_CHECK_ERROR()
            printf("%s\n", &VertexShaderErrorMessage[0]);
        }

        // Compile Fragment Shader
        char const *FragmentSourcePointer = frag.c_str();
        glShaderSource(m_FragmentShader, 1, &FragmentSourcePointer, NULL);
        GL_CHECK_ERROR()
        glCompileShader(m_FragmentShader);
        GL_CHECK_ERROR()

        glGetShaderiv(m_FragmentShader, GL_COMPILE_STATUS, &result);
        GL_CHECK_ERROR()
        glGetShaderiv(m_FragmentShader, GL_INFO_LOG_LENGTH, &InfoLogLength);
        GL_CHECK_ERROR()
        if (InfoLogLength > 0)
        {
            std::vector<char> FragmentShaderErrorMessage(InfoLogLength + 1);
            glGetShaderInfoLog(m_FragmentShader, InfoLogLength, NULL, &FragmentShaderErrorMessage[0]);
            GL_CHECK_ERROR()
            debug::Log::Error("{0}", &FragmentShaderErrorMessage[0]);
        }
    }

    void MaterialPlatformResources::DestroyPlatformResources()
    {
        m_Program.reset();

        if (m_VertexShader != GL_INVALID_VALUE)
        {
            glDeleteShader(m_VertexShader);
            GL_CHECK_ERROR()
            m_VertexShader = GL_INVALID_VALUE;
        }

        if (m_FragmentShader != GL_INVALID_VALUE)
        {
            glDeleteShader(m_FragmentShader);
            GL_CHECK_ERROR()
            m_FragmentShader = GL_INVALID_VALUE;
        }
    }

    void MaterialPlatformResources::ApplyDepthStencil(const RenderState& rs)
    {
        glDepthMask(rs.depthWrite);

        if (rs.depthComp == DepthCompare::None)
        {
            glDisable(GL_DEPTH_TEST);
            GL_CHECK_ERROR()
        }
        else
        {
            glEnable(GL_DEPTH_TEST);
            GL_CHECK_ERROR()
        }

        if (rs.depthComp != DepthCompare::None)
        {
            switch (rs.depthComp)
            {
                case DepthCompare::Less:
                    glDepthFunc(GL_LESS);
                    GL_CHECK_ERROR()
                    break;
                case DepthCompare::LessEqual:
                    glDepthFunc(GL_LEQUAL);
                    GL_CHECK_ERROR()
                    break;
                case DepthCompare::Equal:
                    glDepthFunc(GL_EQUAL);
                    GL_CHECK_ERROR()
                    break;
                case DepthCompare::Greater:
                    glDepthFunc(GL_GREATER);
                    GL_CHECK_ERROR()
                    break;
                case DepthCompare::GreaterEqual:
                    glDepthFunc(GL_GEQUAL);
                    GL_CHECK_ERROR()
                    break;
                default:
                    SPARK_ASSERT(false);
                    break;
            }

            GL_CHECK_ERROR()
        }

        if (!rs.stencilWriteMask && rs.stencilFunc == StencilFunc::None)
        {
            glDisable(GL_STENCIL_TEST);
            GL_CHECK_ERROR()
            return;
        }

        glEnable(GL_STENCIL_TEST);
        GL_CHECK_ERROR()
        glStencilMask(rs.stencilWriteMask);
        GL_CHECK_ERROR()
        if (rs.stencilFunc != StencilFunc::None)
        {
            switch (rs.stencilFunc)
            {
                case StencilFunc::Less:
                    glStencilFunc(GL_LESS, 1, rs.stencilReadMask);
                    GL_CHECK_ERROR()
                    break;
                case StencilFunc::LessEqual:
                    glStencilFunc(GL_LEQUAL, 1, rs.stencilReadMask);
                    GL_CHECK_ERROR()
                    break;
                case StencilFunc::Equal:
                    glStencilFunc(GL_EQUAL, 1, rs.stencilReadMask);
                    GL_CHECK_ERROR()
                    break;
                case StencilFunc::Greater:
                    glStencilFunc(GL_GREATER, 1, rs.stencilReadMask);
                    GL_CHECK_ERROR()
                    break;
                case StencilFunc::GreaterEqual:
                    glStencilFunc(GL_GEQUAL, 1, rs.stencilReadMask);
                    GL_CHECK_ERROR()
                    break;
                case StencilFunc::None:
                    glStencilFunc(GL_NEVER, 0, 0);
                    GL_CHECK_ERROR()
                    break;
            }
        }
    }

    GLuint BlendModeToGLBlendMode(BlendMode blendMode)
    {
        switch (blendMode)
        {
            case BlendMode::Zero:
                return GL_ZERO;
            case BlendMode::One:
                return GL_ONE;
            case BlendMode::SrcColor:
                return GL_SRC_COLOR;
            case BlendMode::OneMinusSrcColor:
                return GL_ONE_MINUS_SRC_COLOR;
            case BlendMode::DstColor:
                return GL_DST_COLOR;
            case BlendMode::OneMinusDstColor:
                return GL_ONE_MINUS_DST_COLOR;
            case BlendMode::SrcAlpha:
                return GL_SRC_ALPHA;
            case BlendMode::OneMinusSrcAlpha:
                return GL_ONE_MINUS_SRC_ALPHA;
            case BlendMode::DstAlpha:
                return GL_DST_ALPHA;
            case BlendMode::OneMinusDstAlpha:
                return GL_ONE_MINUS_DST_ALPHA;
            default:
                SPARK_ASSERT(false);
                return GL_ZERO;
        }
    }

    void MaterialPlatformResources::ApplyBlendMode(BlendMode src,
        BlendMode dest)
    {
        if (src == BlendMode::None || dest == BlendMode::None)
        {
            glDisable(GL_BLEND);
            GL_CHECK_ERROR()
            return;
        }
        else
        {
            glEnable(GL_BLEND);
            GL_CHECK_ERROR()
        }

        glBlendFunc(BlendModeToGLBlendMode(src), BlendModeToGLBlendMode(dest));
        GL_CHECK_ERROR()
    }

    void MaterialPlatformResources::ApplyCullMode(CullMode cull)
    {
        switch (cull)
        {
            case CullMode::Back:
                glEnable(GL_CULL_FACE);
                return glCullFace(GL_BACK);
            case CullMode::Front:
                glEnable(GL_CULL_FACE);
                return glCullFace(GL_FRONT);
            case CullMode::None:
                glDisable(GL_CULL_FACE);
        }
    }
}

#endif
