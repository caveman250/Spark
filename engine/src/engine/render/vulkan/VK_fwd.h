#pragma once

#include "engine/render/render_fwd.h"

#if VULKAN_RENDERER

#include "spark.h"
#include <vulkan/vulkan.h>

namespace se::render::vulkan
{
    template <typename T>
    T VkStruct(const VkStructureType type)
    {
        T ret = {};
        ret.sType = type;
        return ret;
    }
}

#define VK_CHECK(expression)\
{\
    const VkResult vkResult = (expression);\
    if (vkResult != VK_SUCCESS)\
    {\
        debug::Log::Error("Vulkan error {} from {}", static_cast<int>(vkResult), #expression);\
        SPARK_ASSERT(false);\
    }\
}

#endif
