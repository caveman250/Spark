#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include <deque>

namespace se::render::vulkan
{
    struct Buffer
    {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        uint8_t* mapped = nullptr;
    };

    struct DescriptorSet
    {
        VkDescriptorSet set = VK_NULL_HANDLE;
        VkDescriptorPool pool = VK_NULL_HANDLE;
    };

    struct DescriptorBinding
    {
        uint32_t binding = 0;
        VkDescriptorType type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uint32_t count = 1;
        VkShaderStageFlags stages = 0;
    };

    // The device and everything that resources need to create and destroy themselves. Never destroyed, resources owned
    // by static objects can outlive the renderer.
    class VulkanContext
    {
    public:
        static VulkanContext& Get();

        void Init(const std::vector<const char*>& instanceExtensions);

        VkInstance GetInstance() const { return m_Instance; }
        VkPhysicalDevice GetPhysicalDevice() const { return m_PhysicalDevice; }
        VkDevice GetDevice() const { return m_Device; }
        VkQueue GetQueue() const { return m_Queue; }
        uint32_t GetQueueFamily() const { return m_QueueFamily; }
        const VkPhysicalDeviceLimits& GetLimits() const { return m_Properties.limits; }
        VkSampler GetColourSampler() const { return m_ColourSampler; }
        VkSampler GetDepthSampler() const { return m_DepthSampler; }

        // must be held for any use of the queue, resources are uploaded from whichever thread creates them.
        std::mutex& GetQueueMutex() { return m_QueueMutex; }

        uint32_t FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred = 0) const;
        Buffer CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage);
        void DestroyBuffer(const Buffer& buffer);

        void ImmediateSubmit(const std::function<void(VkCommandBuffer)>& record);

        void DeferDestroy(std::function<void()> destroy);
        uint64_t OnFrameSubmitted() { return ++m_SubmittedFrames; }
        void CollectGarbage(uint64_t completedFrame);

        // must only be called from the render thread, which is also where deferred destruction happens.
        DescriptorSet AllocateDescriptorSet(VkDescriptorSetLayout layout);
        void FreeDescriptorSet(const DescriptorSet& set);

        VkDescriptorSetLayout GetDescriptorSetLayout(const std::vector<DescriptorBinding>& bindings);
        VkPipelineLayout GetPipelineLayout(const std::vector<VkDescriptorSetLayout>& sets);

        static void Barrier(VkCommandBuffer commandBuffer);
        static void TransitionImage(VkCommandBuffer commandBuffer, VkImage image, VkImageAspectFlags aspect,
                                    VkImageLayout from, VkImageLayout to);

    private:
        void CreateInstance(std::vector<const char*> extensions);
        void CreateDevice();
        VkSampler CreateSampler(bool depth) const;

        VkInstance m_Instance = VK_NULL_HANDLE;
        VkPhysicalDevice m_PhysicalDevice = VK_NULL_HANDLE;
        VkPhysicalDeviceProperties m_Properties = {};
        VkPhysicalDeviceMemoryProperties m_MemoryProperties = {};
        VkDevice m_Device = VK_NULL_HANDLE;
        VkQueue m_Queue = VK_NULL_HANDLE;
        uint32_t m_QueueFamily = 0;
        VkSampler m_ColourSampler = VK_NULL_HANDLE;
        VkSampler m_DepthSampler = VK_NULL_HANDLE;

        std::mutex m_QueueMutex;
        VkCommandPool m_UploadPool = VK_NULL_HANDLE;

        std::mutex m_GarbageMutex;
        std::deque<std::pair<uint64_t, std::function<void()>>> m_Garbage;
        std::atomic<uint64_t> m_SubmittedFrames = 0;

        std::vector<VkDescriptorPool> m_DescriptorPools;

        std::mutex m_LayoutMutex;
        std::map<std::vector<uint64_t>, VkDescriptorSetLayout> m_SetLayouts;
        std::map<std::vector<VkDescriptorSetLayout>, VkPipelineLayout> m_PipelineLayouts;
    };
}

#endif
