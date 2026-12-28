#include "engine/render/TextureResource.h"
#include "engine/render/render_fwd.h"
#if OPENGL_RENDERER
#include "engine/profiling/Profiler.h"
#include "TextureResource.h"
#include "DeferredOpenGLOperations.h"
#include "engine/asset/texture/Mipmap.h"
#include "engine/asset/texture/Format.h"

namespace se::render
{
    std::shared_ptr<TextureResource> TextureResource::Create(const asset::Texture &texture)
    {
        return std::make_shared<opengl::TextureResource>(texture);
    }
}

namespace se::render::opengl
{
    void TextureResource::CreatePlatformResources()
    {
        render::TextureResource::CreatePlatformResources();
        // may be released again before the deferred operation runs.
        DeferredOpenGLOperations::Get()->RunOrDefer([weak = weak_from_this()]()
        {
            if (const auto self = weak.lock())
            {
                self->CreateTexture();
            }
        });
    }

    void TextureResource::CreateTexture()
    {
        SPARK_PROFILE_FUNCTION()

        SPARK_PROFILE_BEGIN_BLOCK("glGenTextures")
        glGenTextures(1, &m_ID);
        GL_CHECK_ERROR()
        const GLenum textureTarget = m_IsCube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
        glBindTexture(textureTarget, m_ID);
        GL_CHECK_ERROR()

        SPARK_ASSERT(!m_IsCube || m_MipData.empty(), "Cube texture uploads are not supported.");
        if (!m_MipData.empty())
        {
            int level = 0;
            for (const auto& mip : m_MipData)
            {
                if (!IsCompressedFormat(m_Format))
                {
                    SPARK_PROFILE_BEGIN_BLOCK("glTexImage2D")
                    glTexImage2D(textureTarget,
                                           level,
                                           TextureFormatToGLInternalFormat(m_Format),
                                           mip.m_SizeX,
                                           mip.m_SizeY,
                                           0,
                                           TextureFormatToGLFormat(m_Format),
                                           GL_UNSIGNED_BYTE,
                                           mip.m_Data.GetData());
                    GL_CHECK_ERROR()
                }
                else
                {
                    SPARK_PROFILE_BEGIN_BLOCK("glCompressedTexImage2D")
                    glCompressedTexImage2D(textureTarget,
                           level,
                           TextureFormatToGLInternalFormat(m_Format),
                           mip.m_SizeX,
                           mip.m_SizeY,
                           0,
                           static_cast<int>(mip.m_Data.GetSize()),
                           mip.m_Data.GetData());
                    GL_CHECK_ERROR()
                }

                level++;
            }
        }
        else
        {
            if (SPARK_VERIFY(!IsCompressedFormat(m_Format)), "TextureResource::CreatePlatformResources - Compressed format without any mip data?")
            {
                SPARK_PROFILE_BEGIN_BLOCK("glTexImage2D")
                const int faceCount = m_IsCube ? 6 : 1;
                for (int face = 0; face < faceCount; ++face)
                {
                    const GLenum faceTarget = m_IsCube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + face : GL_TEXTURE_2D;
                    glTexImage2D(faceTarget,
                                 0,
                                 TextureFormatToGLInternalFormat(m_Format),
                                 static_cast<GLsizei>(m_Width),
                                 static_cast<GLsizei>(m_Height),
                                 0,
                                 TextureFormatToGLFormat(m_Format),
                                 GL_UNSIGNED_BYTE,
                                 nullptr);
                    GL_CHECK_ERROR()
                }
            }
        }

        SPARK_PROFILE_BEGIN_BLOCK("Set Params")
        glTexParameteri(textureTarget, GL_TEXTURE_WRAP_S, GL_REPEAT);
        GL_CHECK_ERROR()
        glTexParameteri(textureTarget, GL_TEXTURE_WRAP_T, GL_REPEAT);
        GL_CHECK_ERROR()
        glTexParameteri(textureTarget, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        GL_CHECK_ERROR()
        glTexParameteri(textureTarget, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        GL_CHECK_ERROR()

        glTexParameterf(textureTarget, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16.f);
        GL_CHECK_ERROR()

        if (asset::texture::IsDepthFormat(m_Format))
        {
            glTexParameteri(textureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(textureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            if (m_IsCube)
            {
                glTexParameteri(textureTarget, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            }
            glTexParameteri(textureTarget, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(textureTarget, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(textureTarget, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glTexParameteri(textureTarget, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
            GL_CHECK_ERROR()
        }
        SPARK_PROFILE_END_BLOCK
    }

    GLuint TextureResource::TextureFormatToGLInternalFormat(asset::texture::Format format)
    {
        switch (format)
        {
            case asset::texture::Format::R8:
                return GL_R8;
            case asset::texture::Format::DXT5:
                return GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
            case asset::texture::Format::BC7:
                return GL_COMPRESSED_RGBA_BPTC_UNORM;
            case asset::texture::Format::BGRA8:
                return GL_RGBA8;
            case asset::texture::Format::RGBA8:
                return GL_RGBA;
            case asset::texture::Format::Depth16:
                return GL_DEPTH_COMPONENT16;
            case asset::texture::Format::Depth32:
                return GL_DEPTH_COMPONENT32F;
            default:
                SPARK_ASSERT(false, "Unsupported GL format");
                return GL_INVALID_VALUE;
        }
    }

    void TextureResource::Bind(size_t i)
    {
        glBindTextureUnit(static_cast<GLuint>(i), m_ID);
        GL_CHECK_ERROR()
    }

    GLuint TextureResource::TextureFormatToGLFormat(asset::texture::Format format)
    {
        switch (format)
        {
            case asset::texture::Format::R8:
                return GL_RED;
            case asset::texture::Format::DXT5:
                return GL_RGBA;
            case asset::texture::Format::BC7:
                return GL_RGBA;
            case asset::texture::Format::BGRA8:
                return GL_BGRA;
            case asset::texture::Format::RGBA8:
                return GL_RGBA;
            case asset::texture::Format::Depth16:
            case asset::texture::Format::Depth32:
                return GL_DEPTH_COMPONENT;
            default:
                SPARK_ASSERT(false, "Unsupported GL format");
            return GL_INVALID_VALUE;

        }
    }
}
#endif
