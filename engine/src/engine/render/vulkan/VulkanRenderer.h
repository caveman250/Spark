#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "VulkanContext.h"
#include "engine/render/Renderer.h"

namespace se::render
{
    class MaterialState;
}

namespace se::render::vulkan
{
    class FrameBuffer;
    class MaterialInstancePlatformResources;
    class TextureResource;
    class VertexBuffer;

    class VulkanRenderer : public Renderer
    {
    public:
        RenderAPI GetRenderAPIType() const override { return RenderAPI::Vulkan; }
        void Init() override;
        void Render() override;
        bool SupportsMultiThreadedRendering() const override { return true; }

        void BeginDebugEvent(const char* name) override;
        void EndDebugEvent() override;
        void SetViewport(const RenderViewport& viewport) override { m_Viewport = viewport; }

        // must be called before the window is destroyed. The render thread must be idle.
        void ReleaseSurface();

        VkCommandBuffer GetCommandBuffer() const { return m_CommandBuffer; }
        uint64_t GetFrameNumber() const { return m_FrameNumber; }

        VkDescriptorBufferInfo AllocateUniforms(const std::vector<uint8_t>& data);
        const TextureResource& GetDummyTexture(bool depth, bool cube);

        using Renderer::Resolve;

        void BeginTarget(FrameBuffer* target);
        void EndTarget();
        // outRgba is filled once the frame being recorded has been rendered, and must stay alive until then.
        void ReadPixels(const FrameBuffer& source, std::vector<uint8_t>& outRgba);
        void Clear(bool colour, bool depth, const math::Vec4& value);
        void SetScissor(const std::optional<ui::Rect>& scissor) { m_Scissor = scissor; }
        void SetInstanceUniforms(MaterialInstancePlatformResources* uniforms) { m_InstanceUniforms = uniforms; }
        void SetSharedUniforms(MaterialInstancePlatformResources* uniforms) { m_SharedUniforms = uniforms; }
        void Draw(MaterialState& material, const VertexBuffer& vertexBuffer, uint32_t count, bool indexed, uint32_t firstIndex = 0);

    protected:
        void ResetRenderState() override;

    private:
        struct FrameResources
        {
            VkCommandPool commandPool = VK_NULL_HANDLE;
            VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
            VkFence complete = VK_NULL_HANDLE;
            VkSemaphore imageAcquired = VK_NULL_HANDLE;
            uint64_t submitted = 0;
            std::vector<Buffer> uniformBuffers;
            size_t uniformBuffer = 0;
            VkDeviceSize uniformOffset = 0;
        };

        struct Readback
        {
            Buffer buffer;
            std::vector<uint8_t>* pixels = nullptr;
            size_t size = 0;
            bool swapRedBlue = false;
        };

        void CompleteReadbacks(const FrameResources& frame);
        void CreateFrameResources();
        void CreateSurface();
        bool CreateSwapchain(const math::IntVec2& size);
        void DestroySwapchain();
        void RecordAndPresent(FrameResources& frame, uint32_t imageIndex);
        void BeginPass();
        void EndPass();
        math::IntVec2 GetTargetSize() const;
        VkFormat GetColourFormat() const;
        VkFormat GetDepthFormat() const;

        std::array<FrameResources, FrameCount> m_FrameResources = {};
        uint64_t m_FrameNumber = 0;
        std::vector<Readback> m_Readbacks;

        VkSurfaceKHR m_Surface = VK_NULL_HANDLE;
        VkSwapchainKHR m_Swapchain = VK_NULL_HANDLE;
        VkExtent2D m_Extent = {};
        math::IntVec2 m_SwapchainWindowSize = {};
        bool m_SwapchainStale = false;
        std::vector<VkImage> m_Images;
        std::vector<VkImageView> m_ImageViews;
        std::vector<VkSemaphore> m_RenderComplete;
        VkImage m_DepthImage = VK_NULL_HANDLE;
        VkDeviceMemory m_DepthMemory = VK_NULL_HANDLE;
        VkImageView m_DepthView = VK_NULL_HANDLE;

        VkCommandBuffer m_CommandBuffer = VK_NULL_HANDLE;
        uint32_t m_ImageIndex = 0;
        FrameBuffer* m_Target = nullptr;
        bool m_InPass = false;
        bool m_ClearSwapchain = false;
        std::optional<RenderViewport> m_Viewport;
        std::optional<ui::Rect> m_Scissor;
        MaterialInstancePlatformResources* m_InstanceUniforms = nullptr;
        MaterialInstancePlatformResources* m_SharedUniforms = nullptr;

        std::array<std::shared_ptr<TextureResource>, 4> m_DummyTextures = {};

        PFN_vkCmdBeginDebugUtilsLabelEXT m_BeginLabel = nullptr;
        PFN_vkCmdEndDebugUtilsLabelEXT m_EndLabel = nullptr;
    };
}

#endif
