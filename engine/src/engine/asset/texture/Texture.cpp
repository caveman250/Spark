#include "Texture.h"

#include "Format.h"
#include "Mipmap.h"
#include "engine/profiling/Profiler.h"
#include "engine/asset/builder/TextureBlueprint.h"
#include "engine/render/TextureResource.h"

namespace se::asset
{
    Texture::Texture()
    {
    }

    Texture::Texture(uint32_t width,
            uint32_t height,
            texture::Format format,
            texture::Usage usage)
            : m_Width(width)
            , m_Height(height)
            , m_MipCount(0)
            , m_Format(format)
            , m_Usage(usage)
    {}

    Texture::~Texture()
    {
        Release();
    }

    std::shared_ptr<meta::MetaData> Texture::CreateMetaData() const
    {
        return std::make_shared<meta::TextureMetaData>(m_Path);
    }

    void Texture::Release()
    {
        for (auto& mip : m_Mips)
        {
            mip.m_Data.Release();
        }
    }

    std::shared_ptr<Texture> Texture::FromRawData(uint32_t width, uint32_t height, const memory::BinaryBlob &blob, texture::Format format, texture::Usage usage)
    {
        std::shared_ptr<Texture> ret = std::make_shared<Texture>();
        ret->m_Width = width;
        ret->m_Height = height;
        ret->m_Mips.push_back(texture::Mipmap(blob, width, height));
        ret->m_Format = format;
        ret->m_MipCount = 1;
        ret->m_Usage = usage;
        return ret;
    }

    std::shared_ptr<Texture> Texture::Create(uint32_t width, uint32_t height, texture::Format format, texture::Usage usage)
    {
        return std::shared_ptr<Texture>(new Texture(width, height, format, usage));
    }

    std::shared_ptr<Texture> Texture::CreateCube(uint32_t size, texture::Format format, texture::Usage usage)
    {
        auto texture = std::shared_ptr<Texture>(new Texture(size, size, format, usage));
        texture->m_IsCube = true;
        return texture;
    }

    const std::shared_ptr<render::TextureResource> &Texture::GetPlatformResource()
    {
        SPARK_PROFILE_FUNCTION()
        if (!m_PlatformResource)
        {
            m_PlatformResource = render::TextureResource::Create(*this);
        }

        if (!m_PlatformResource->HasCreatedPlatformResources())
        {
            m_PlatformResource->CreatePlatformResources();
        }
        return m_PlatformResource;
    }
}
