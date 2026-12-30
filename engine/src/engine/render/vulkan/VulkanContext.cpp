#include "VulkanContext.h"

#if VULKAN_RENDERER

#include <cstring>

namespace se::render::vulkan
{
    static VKAPI_ATTR VkBool32 VKAPI_CALL OnValidationMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                              VkDebugUtilsMessageTypeFlagsEXT,
                                                              const VkDebugUtilsMessengerCallbackDataEXT* data,
                                                              void*)
    {
        if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        {
            debug::Log::Error("{}", data->pMessage);
        }
        else
        {
            debug::Log::Info("{}", data->pMessage);
        }
        return VK_FALSE;
    }

    VulkanContext& VulkanContext::Get()
    {
        static VulkanContext* instance = new VulkanContext();
        return *instance;
    }

    void VulkanContext::Init(const std::vector<const char*>& instanceExtensions)
    {
        CreateInstance(instanceExtensions);
        CreateDevice();

        auto poolInfo = VkStruct<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
        poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolInfo.queueFamilyIndex = m_QueueFamily;
        VK_CHECK(vkCreateCommandPool(m_Device, &poolInfo, nullptr, &m_UploadPool));

        m_ColourSampler = CreateSampler(false);
        m_DepthSampler = CreateSampler(true);
    }

    void VulkanContext::CreateInstance(std::vector<const char*> extensions)
    {
        std::vector<const char*> layers;
#if SPARK_VULKAN_VALIDATION
        uint32_t layerCount = 0;
        vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
        std::vector<VkLayerProperties> available(layerCount);
        vkEnumerateInstanceLayerProperties(&layerCount, available.data());
        for (const auto& layer : available)
        {
            if (strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0)
            {
                layers.push_back("VK_LAYER_KHRONOS_validation");
            }
        }
#endif

        uint32_t extensionCount = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> availableExtensions(extensionCount);
        vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, availableExtensions.data());
        const bool hasDebugUtils = std::ranges::any_of(availableExtensions, [](const auto& extension)
        {
            return strcmp(extension.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0;
        });
        if (hasDebugUtils)
        {
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

        auto appInfo = VkStruct<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);
        appInfo.pApplicationName = "Spark";
        appInfo.pEngineName = "Spark";
        appInfo.apiVersion = VK_API_VERSION_1_3;

        auto messengerInfo = VkStruct<VkDebugUtilsMessengerCreateInfoEXT>(VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT);
        messengerInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messengerInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        messengerInfo.pfnUserCallback = &OnValidationMessage;

        auto createInfo = VkStruct<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();
        createInfo.enabledLayerCount = static_cast<uint32_t>(layers.size());
        createInfo.ppEnabledLayerNames = layers.data();
        if (vkCreateInstance(&createInfo, nullptr, &m_Instance) != VK_SUCCESS)
        {
            debug::Log::Fatal("Failed to create a Vulkan 1.3 instance");
        }

        if (hasDebugUtils && !layers.empty())
        {
            const auto createMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(m_Instance, "vkCreateDebugUtilsMessengerEXT"));
            VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
            VK_CHECK(createMessenger(m_Instance, &messengerInfo, nullptr, &messenger));
        }
    }

    void VulkanContext::CreateDevice()
    {
        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(m_Instance, &deviceCount, nullptr);
        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(m_Instance, &deviceCount, devices.data());

        int bestScore = -1;
        for (const auto device : devices)
        {
            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(device, &properties);
            if (properties.apiVersion < VK_API_VERSION_1_3)
            {
                continue;
            }

            uint32_t familyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, nullptr);
            std::vector<VkQueueFamilyProperties> families(familyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, families.data());
            const auto graphics = std::ranges::find_if(families, [](const auto& family) { return family.queueFlags & VK_QUEUE_GRAPHICS_BIT; });
            if (graphics == families.end())
            {
                continue;
            }

            const int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2
                : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1 : 0;
            if (score > bestScore)
            {
                bestScore = score;
                m_PhysicalDevice = device;
                m_Properties = properties;
                m_QueueFamily = static_cast<uint32_t>(graphics - families.begin());
            }
        }

        if (m_PhysicalDevice == VK_NULL_HANDLE)
        {
            debug::Log::Fatal("No GPU with Vulkan 1.3 support found");
        }
        vkGetPhysicalDeviceMemoryProperties(m_PhysicalDevice, &m_MemoryProperties);

        const float priority = 1.f;
        auto queueInfo = VkStruct<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
        queueInfo.queueFamilyIndex = m_QueueFamily;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;

        auto features13 = VkStruct<VkPhysicalDeviceVulkan13Features>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES);
        features13.dynamicRendering = VK_TRUE;
        features13.synchronization2 = VK_TRUE;

        auto features = VkStruct<VkPhysicalDeviceFeatures2>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
        features.pNext = &features13;
        features.features.samplerAnisotropy = VK_TRUE;
        features.features.textureCompressionBC = VK_TRUE;
        features.features.shaderSampledImageArrayDynamicIndexing = VK_TRUE;

        const char* extensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
        auto createInfo = VkStruct<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
        createInfo.pNext = &features;
        createInfo.queueCreateInfoCount = 1;
        createInfo.pQueueCreateInfos = &queueInfo;
        createInfo.enabledExtensionCount = 1;
        createInfo.ppEnabledExtensionNames = extensions;
        if (vkCreateDevice(m_PhysicalDevice, &createInfo, nullptr, &m_Device) != VK_SUCCESS)
        {
            debug::Log::Fatal("Failed to create the Vulkan device");
        }
        vkGetDeviceQueue(m_Device, m_QueueFamily, 0, &m_Queue);

        debug::Log::Info("GPU model: {}", m_Properties.deviceName);
    }

    VkSampler VulkanContext::CreateSampler(const bool depth) const
    {
        auto info = VkStruct<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
        info.magFilter = depth ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        info.minFilter = info.magFilter;
        info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        info.addressModeU = depth ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        info.addressModeV = info.addressModeU;
        info.addressModeW = info.addressModeU;
        info.anisotropyEnable = !depth;
        info.maxAnisotropy = std::min(16.f, m_Properties.limits.maxSamplerAnisotropy);
        info.compareEnable = depth;
        info.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        VkSampler sampler = VK_NULL_HANDLE;
        VK_CHECK(vkCreateSampler(m_Device, &info, nullptr, &sampler));
        return sampler;
    }

    uint32_t VulkanContext::FindMemoryType(const uint32_t typeBits, const VkMemoryPropertyFlags required,
                                           const VkMemoryPropertyFlags preferred) const
    {
        for (const VkMemoryPropertyFlags wanted : { required | preferred, required })
        {
            for (uint32_t i = 0; i < m_MemoryProperties.memoryTypeCount; ++i)
            {
                if ((typeBits & (1u << i)) && (m_MemoryProperties.memoryTypes[i].propertyFlags & wanted) == wanted)
                {
                    return i;
                }
            }
        }
        debug::Log::Fatal("No suitable Vulkan memory type");
        return 0;
    }

    Buffer VulkanContext::CreateBuffer(const VkDeviceSize size, const VkBufferUsageFlags usage)
    {
        Buffer ret;
        auto info = VkStruct<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
        info.size = size;
        info.usage = usage;
        VK_CHECK(vkCreateBuffer(m_Device, &info, nullptr, &ret.buffer));

        VkMemoryRequirements requirements;
        vkGetBufferMemoryRequirements(m_Device, ret.buffer, &requirements);
        auto allocateInfo = VkStruct<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
        allocateInfo.allocationSize = requirements.size;
        allocateInfo.memoryTypeIndex = FindMemoryType(requirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            usage == VK_BUFFER_USAGE_TRANSFER_SRC_BIT ? 0
                : usage == VK_BUFFER_USAGE_TRANSFER_DST_BIT ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT
                : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK(vkAllocateMemory(m_Device, &allocateInfo, nullptr, &ret.memory));
        VK_CHECK(vkBindBufferMemory(m_Device, ret.buffer, ret.memory, 0));
        VK_CHECK(vkMapMemory(m_Device, ret.memory, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void**>(&ret.mapped)));
        return ret;
    }

    void VulkanContext::DestroyBuffer(const Buffer& buffer)
    {
        vkDestroyBuffer(m_Device, buffer.buffer, nullptr);
        vkFreeMemory(m_Device, buffer.memory, nullptr);
    }

    void VulkanContext::ImmediateSubmit(const std::function<void(VkCommandBuffer)>& record)
    {
        const auto guard = std::lock_guard(m_QueueMutex);

        auto allocateInfo = VkStruct<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
        allocateInfo.commandPool = m_UploadPool;
        allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocateInfo.commandBufferCount = 1;
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        VK_CHECK(vkAllocateCommandBuffers(m_Device, &allocateInfo, &commandBuffer));

        auto beginInfo = VkStruct<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK(vkBeginCommandBuffer(commandBuffer, &beginInfo));
        record(commandBuffer);
        VK_CHECK(vkEndCommandBuffer(commandBuffer));

        auto submitInfo = VkStruct<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;
        VK_CHECK(vkQueueSubmit(m_Queue, 1, &submitInfo, VK_NULL_HANDLE));
        VK_CHECK(vkQueueWaitIdle(m_Queue));
        vkFreeCommandBuffers(m_Device, m_UploadPool, 1, &commandBuffer);
    }

    void VulkanContext::DeferDestroy(std::function<void()> destroy)
    {
        const auto guard = std::lock_guard(m_GarbageMutex);
        m_Garbage.emplace_back(m_SubmittedFrames + 1, std::move(destroy));
    }

    void VulkanContext::CollectGarbage(const uint64_t completedFrame)
    {
        std::vector<std::function<void()>> ready;
        {
            const auto guard = std::lock_guard(m_GarbageMutex);
            while (!m_Garbage.empty() && m_Garbage.front().first <= completedFrame)
            {
                ready.push_back(std::move(m_Garbage.front().second));
                m_Garbage.pop_front();
            }
        }
        for (const auto& destroy : ready)
        {
            destroy();
        }
    }

    DescriptorSet VulkanContext::AllocateDescriptorSet(const VkDescriptorSetLayout layout)
    {
        auto allocateInfo = VkStruct<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &layout;

        DescriptorSet ret;
        for (const auto pool : m_DescriptorPools | std::views::reverse)
        {
            allocateInfo.descriptorPool = pool;
            if (vkAllocateDescriptorSets(m_Device, &allocateInfo, &ret.set) == VK_SUCCESS)
            {
                ret.pool = pool;
                return ret;
            }
        }

        const VkDescriptorPoolSize sizes[] = {
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2048 },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2048 }
        };
        auto info = VkStruct<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        info.maxSets = 1024;
        info.poolSizeCount = 2;
        info.pPoolSizes = sizes;
        VK_CHECK(vkCreateDescriptorPool(m_Device, &info, nullptr, &ret.pool));
        m_DescriptorPools.push_back(ret.pool);

        allocateInfo.descriptorPool = ret.pool;
        VK_CHECK(vkAllocateDescriptorSets(m_Device, &allocateInfo, &ret.set));
        return ret;
    }

    void VulkanContext::FreeDescriptorSet(const DescriptorSet& set)
    {
        VK_CHECK(vkFreeDescriptorSets(m_Device, set.pool, 1, &set.set));
    }

    VkDescriptorSetLayout VulkanContext::GetDescriptorSetLayout(const std::vector<DescriptorBinding>& bindings)
    {
        std::vector<uint64_t> key;
        std::vector<VkDescriptorSetLayoutBinding> vkBindings;
        for (const auto& binding : bindings)
        {
            key.push_back(static_cast<uint64_t>(binding.binding) | static_cast<uint64_t>(binding.count) << 16 |
                          static_cast<uint64_t>(binding.type) << 32 | static_cast<uint64_t>(binding.stages) << 48);
            vkBindings.push_back({ binding.binding, binding.type, binding.count, binding.stages, nullptr });
        }

        const auto guard = std::lock_guard(m_LayoutMutex);
        auto& layout = m_SetLayouts[key];
        if (layout == VK_NULL_HANDLE)
        {
            auto info = VkStruct<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
            info.bindingCount = static_cast<uint32_t>(vkBindings.size());
            info.pBindings = vkBindings.data();
            VK_CHECK(vkCreateDescriptorSetLayout(m_Device, &info, nullptr, &layout));
        }
        return layout;
    }

    VkPipelineLayout VulkanContext::GetPipelineLayout(const std::vector<VkDescriptorSetLayout>& sets)
    {
        const auto guard = std::lock_guard(m_LayoutMutex);
        auto& layout = m_PipelineLayouts[sets];
        if (layout == VK_NULL_HANDLE)
        {
            auto info = VkStruct<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
            info.setLayoutCount = static_cast<uint32_t>(sets.size());
            info.pSetLayouts = sets.data();
            VK_CHECK(vkCreatePipelineLayout(m_Device, &info, nullptr, &layout));
        }
        return layout;
    }

    void VulkanContext::Barrier(const VkCommandBuffer commandBuffer)
    {
        auto barrier = VkStruct<VkMemoryBarrier2>(VK_STRUCTURE_TYPE_MEMORY_BARRIER_2);
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;

        auto dependency = VkStruct<VkDependencyInfo>(VK_STRUCTURE_TYPE_DEPENDENCY_INFO);
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &dependency);
    }

    void VulkanContext::TransitionImage(const VkCommandBuffer commandBuffer, const VkImage image, const VkImageAspectFlags aspect,
                                        const VkImageLayout from, const VkImageLayout to)
    {
        auto barrier = VkStruct<VkImageMemoryBarrier2>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2);
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };

        auto dependency = VkStruct<VkDependencyInfo>(VK_STRUCTURE_TYPE_DEPENDENCY_INFO);
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &dependency);
    }
}

#endif
