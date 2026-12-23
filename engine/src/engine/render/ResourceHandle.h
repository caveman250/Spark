#pragma once

#include "spark.h"
#include <compare>
#include <cstdint>

namespace se::render
{
    class ResourceHandle
    {
    public:
        ResourceHandle() = default;
        ResourceHandle(const ResourceHandle& other);
        ResourceHandle(ResourceHandle&& other) noexcept;
        ResourceHandle& operator=(const ResourceHandle& other);
        ResourceHandle& operator=(ResourceHandle&& other) noexcept;
        ~ResourceHandle();

        explicit operator bool() const { return m_Generation != 0; }
        void Reset();

        bool operator==(const ResourceHandle&) const = default;
        std::strong_ordering operator<=>(const ResourceHandle&) const = default;

    private:
        uint32_t m_Index = 0;
        uint32_t m_Generation = 0; // 0 is never a live resource.

        friend class RenderResourceRegistry;
    };

    struct MaterialPlatformResourcesHandle : ResourceHandle
    {
    };

    struct MaterialInstancePlatformResourcesHandle : ResourceHandle
    {
    };

    struct TextureResourceHandle : ResourceHandle
    {
    };

    struct VertexBufferHandle : ResourceHandle
    {
    };

    struct IndexBufferHandle : ResourceHandle
    {
    };

    struct FrameBufferHandle : ResourceHandle
    {
    };
}
