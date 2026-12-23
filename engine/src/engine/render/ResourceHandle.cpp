#include "ResourceHandle.h"

#include "RenderResourceRegistry.h"
#include "Renderer.h"

namespace se::render
{
    ResourceHandle::ResourceHandle(const ResourceHandle& other)
        : m_Index(other.m_Index)
        , m_Generation(other.m_Generation)
    {
        RenderResourceRegistry::AddRef(*this);
    }

    ResourceHandle::ResourceHandle(ResourceHandle&& other) noexcept
        : m_Index(std::exchange(other.m_Index, 0))
        , m_Generation(std::exchange(other.m_Generation, 0))
    {
    }

    ResourceHandle& ResourceHandle::operator=(const ResourceHandle& other)
    {
        if (this != &other)
        {
            RenderResourceRegistry::AddRef(other);
            RenderResourceRegistry::Release(*this);
            m_Index = other.m_Index;
            m_Generation = other.m_Generation;
        }
        return *this;
    }

    ResourceHandle& ResourceHandle::operator=(ResourceHandle&& other) noexcept
    {
        if (this != &other)
        {
            RenderResourceRegistry::Release(*this);
            m_Index = std::exchange(other.m_Index, 0);
            m_Generation = std::exchange(other.m_Generation, 0);
        }
        return *this;
    }

    ResourceHandle::~ResourceHandle()
    {
        RenderResourceRegistry::Release(*this);
    }

    void ResourceHandle::Reset()
    {
        RenderResourceRegistry::Release(*this);
        m_Index = 0;
        m_Generation = 0;
    }
}
