#include "VulkanRenderer.h"

#if VULKAN_RENDERER

#include "FrameBuffer.h"
#include "MaterialInstancePlatformResources.h"
#include "MaterialPlatformResources.h"
#include "TextureResource.h"
#include "VertexBuffer.h"
#include "engine/Application.h"
#include "engine/asset/texture/Texture.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/MaterialState.h"
#if SPARK_PLATFORM_WINDOWS
#include "platform/windows/Window.h"
#else
#include "platform/linux/Window.h"
#include <SDL2/SDL_vulkan.h>
#endif
#include <cstring>

namespace se::render::vulkan
{
    static constexpr VkFormat SwapchainFormat = VK_FORMAT_B8G8R8A8_UNORM;
    static constexpr VkFormat SwapchainDepthFormat = VK_FORMAT_D32_SFLOAT;
    static constexpr VkDeviceSize UniformBufferSize = 4 * 1024 * 1024;

#if SPARK_PLATFORM_WINDOWS
    static std::vector<const char*> GetSurfaceExtensions()
    {
        return { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME };
    }

    static VkSurfaceKHR CreateWindowSurface(const VkInstance instance)
    {
        const auto* window = static_cast<se::windows::Window*>(Application::Get()->GetWindow());
        auto info = VkStruct<VkWin32SurfaceCreateInfoKHR>(VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR);
        info.hinstance = GetModuleHandle(nullptr);
        info.hwnd = window->GetHWND();
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (const VkResult result = vkCreateWin32SurfaceKHR(instance, &info, nullptr, &surface); result != VK_SUCCESS)
        {
            debug::Log::Fatal("Failed to create a Vulkan surface: {}", static_cast<int>(result));
        }
        return surface;
    }
#else
    static std::vector<const char*> GetSurfaceExtensions()
    {
        auto* window = SDL_CreateWindow("Spark", 0, 0, 1, 1, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
        if (!window)
        {
            debug::Log::Fatal("Failed to create a Vulkan window: {}", SDL_GetError());
        }
        uint32_t count = 0;
        SDL_Vulkan_GetInstanceExtensions(window, &count, nullptr);
        std::vector<const char*> extensions(count);
        SDL_Vulkan_GetInstanceExtensions(window, &count, extensions.data());
        SDL_DestroyWindow(window);
        return extensions;
    }

    static VkSurfaceKHR CreateWindowSurface(const VkInstance instance)
    {
        const auto* window = static_cast<se::linux::Window*>(Application::Get()->GetWindow());
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (!SDL_Vulkan_CreateSurface(window->GetSDLWindow(), instance, &surface))
        {
            debug::Log::Fatal("Failed to create a Vulkan surface: {}", SDL_GetError());
        }
        return surface;
    }
#endif

    void VulkanRenderer::Init()
    {
        auto& context = VulkanContext::Get();
        context.Init(GetSurfaceExtensions());

        m_BeginLabel = reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(vkGetInstanceProcAddr(context.GetInstance(), "vkCmdBeginDebugUtilsLabelEXT"));
        m_EndLabel = reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(vkGetInstanceProcAddr(context.GetInstance(), "vkCmdEndDebugUtilsLabelEXT"));

        CreateFrameResources();
    }

    void VulkanRenderer::CreateFrameResources()
    {
        const auto& context = VulkanContext::Get();
        const auto device = context.GetDevice();
        for (auto& frame : m_FrameResources)
        {
            auto poolInfo = VkStruct<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
            poolInfo.queueFamilyIndex = context.GetQueueFamily();
            VK_CHECK(vkCreateCommandPool(device, &poolInfo, nullptr, &frame.commandPool));

            auto allocateInfo = VkStruct<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
            allocateInfo.commandPool = frame.commandPool;
            allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocateInfo.commandBufferCount = 1;
            VK_CHECK(vkAllocateCommandBuffers(device, &allocateInfo, &frame.commandBuffer));

            auto fenceInfo = VkStruct<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
            fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            VK_CHECK(vkCreateFence(device, &fenceInfo, nullptr, &frame.complete));

            const auto semaphoreInfo = VkStruct<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);
            VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &frame.imageAcquired));
        }
    }

    void VulkanRenderer::CreateSurface()
    {
        auto& context = VulkanContext::Get();
        m_Surface = CreateWindowSurface(context.GetInstance());

        VkBool32 supported = VK_FALSE;
        VK_CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(context.GetPhysicalDevice(), context.GetQueueFamily(), m_Surface, &supported));
        if (!supported)
        {
            debug::Log::Fatal("The Vulkan graphics queue can't present to this window");
        }
    }

    bool VulkanRenderer::CreateSwapchain(const math::IntVec2& size)
    {
        auto& context = VulkanContext::Get();
        const auto device = context.GetDevice();
        DestroySwapchain();

        VkSurfaceCapabilitiesKHR capabilities;
        VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(context.GetPhysicalDevice(), m_Surface, &capabilities));
        m_Extent = capabilities.currentExtent;
        if (m_Extent.width == UINT32_MAX)
        {
            m_Extent = { static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y) };
        }
        if (m_Extent.width == 0 || m_Extent.height == 0)
        {
            return false;
        }

        uint32_t modeCount = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(context.GetPhysicalDevice(), m_Surface, &modeCount, nullptr);
        std::vector<VkPresentModeKHR> modes(modeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(context.GetPhysicalDevice(), m_Surface, &modeCount, modes.data());
        VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
        for (const auto preferred : { VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR })
        {
            if (std::ranges::find(modes, preferred) != modes.end())
            {
                presentMode = preferred;
                break;
            }
        }

        auto info = VkStruct<VkSwapchainCreateInfoKHR>(VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR);
        info.surface = m_Surface;
        info.minImageCount = capabilities.minImageCount + 1;
        if (capabilities.maxImageCount > 0)
        {
            info.minImageCount = std::min(info.minImageCount, capabilities.maxImageCount);
        }
        info.imageFormat = SwapchainFormat;
        info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        info.imageExtent = m_Extent;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = capabilities.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = presentMode;
        info.clipped = VK_TRUE;
        VK_CHECK(vkCreateSwapchainKHR(device, &info, nullptr, &m_Swapchain));

        uint32_t imageCount = 0;
        vkGetSwapchainImagesKHR(device, m_Swapchain, &imageCount, nullptr);
        m_Images.resize(imageCount);
        vkGetSwapchainImagesKHR(device, m_Swapchain, &imageCount, m_Images.data());

        auto viewInfo = VkStruct<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = SwapchainFormat;
        viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        const auto semaphoreInfo = VkStruct<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);
        m_ImageViews.resize(imageCount);
        m_RenderComplete.resize(imageCount);
        for (uint32_t i = 0; i < imageCount; ++i)
        {
            viewInfo.image = m_Images[i];
            VK_CHECK(vkCreateImageView(device, &viewInfo, nullptr, &m_ImageViews[i]));
            VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &m_RenderComplete[i]));
        }

        auto depthInfo = VkStruct<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
        depthInfo.imageType = VK_IMAGE_TYPE_2D;
        depthInfo.format = SwapchainDepthFormat;
        depthInfo.extent = { m_Extent.width, m_Extent.height, 1 };
        depthInfo.mipLevels = 1;
        depthInfo.arrayLayers = 1;
        depthInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        depthInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        VK_CHECK(vkCreateImage(device, &depthInfo, nullptr, &m_DepthImage));

        VkMemoryRequirements requirements;
        vkGetImageMemoryRequirements(device, m_DepthImage, &requirements);
        auto allocateInfo = VkStruct<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
        allocateInfo.allocationSize = requirements.size;
        allocateInfo.memoryTypeIndex = context.FindMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK(vkAllocateMemory(device, &allocateInfo, nullptr, &m_DepthMemory));
        VK_CHECK(vkBindImageMemory(device, m_DepthImage, m_DepthMemory, 0));

        viewInfo.image = m_DepthImage;
        viewInfo.format = SwapchainDepthFormat;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        VK_CHECK(vkCreateImageView(device, &viewInfo, nullptr, &m_DepthView));

        m_SwapchainWindowSize = size;
        m_SwapchainStale = false;
        return true;
    }

    void VulkanRenderer::DestroySwapchain()
    {
        if (!m_Swapchain)
        {
            return;
        }

        auto& context = VulkanContext::Get();
        const auto device = context.GetDevice();
        {
            const auto guard = std::lock_guard(context.GetQueueMutex());
            vkDeviceWaitIdle(device);
        }
        for (const auto view : m_ImageViews)
        {
            vkDestroyImageView(device, view, nullptr);
        }
        for (const auto semaphore : m_RenderComplete)
        {
            vkDestroySemaphore(device, semaphore, nullptr);
        }
        vkDestroyImageView(device, m_DepthView, nullptr);
        vkDestroyImage(device, m_DepthImage, nullptr);
        vkFreeMemory(device, m_DepthMemory, nullptr);
        vkDestroySwapchainKHR(device, m_Swapchain, nullptr);
        m_Swapchain = VK_NULL_HANDLE;
    }

    void VulkanRenderer::ReleaseSurface()
    {
        DestroySwapchain();
        if (m_Surface)
        {
            vkDestroySurfaceKHR(VulkanContext::Get().GetInstance(), m_Surface, nullptr);
            m_Surface = VK_NULL_HANDLE;
        }
    }

    void VulkanRenderer::Render()
    {
        SPARK_PROFILE_BEGIN_BLOCK("VulkanRenderer::Render");
        auto& context = VulkanContext::Get();
        const auto device = context.GetDevice();
        if (!m_Surface)
        {
            CreateSurface();
        }

        auto& frame = m_FrameResources[m_FrameNumber % FrameCount];
        VK_CHECK(vkWaitForFences(device, 1, &frame.complete, VK_TRUE, UINT64_MAX));
        context.CollectGarbage(frame.submitted);

        const auto size = GetRenderWindowSize();
        if (size.x <= 0 || size.y <= 0)
        {
            return;
        }
        if (!m_Swapchain || m_SwapchainStale || size.x != m_SwapchainWindowSize.x || size.y != m_SwapchainWindowSize.y)
        {
            if (!CreateSwapchain(size))
            {
                return;
            }
        }

        uint32_t imageIndex = 0;
        const VkResult acquired = vkAcquireNextImageKHR(device, m_Swapchain, UINT64_MAX, frame.imageAcquired, VK_NULL_HANDLE, &imageIndex);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR)
        {
            m_SwapchainStale = true;
            return;
        }
        if (acquired != VK_SUBOPTIMAL_KHR)
        {
            VK_CHECK(acquired);
        }

        RecordAndPresent(frame, imageIndex);
        CompleteReadbacks(frame);
    }

    void VulkanRenderer::ReadPixels(const FrameBuffer& source, std::vector<uint8_t>& outRgba)
    {
        EndPass();

        const auto& colour = source.GetColour();
        const auto size = source.GetSize();
        Readback readback = {};
        readback.pixels = &outRgba;
        readback.size = static_cast<size_t>(size.x) * size.y * 4;
        readback.swapRedBlue = colour->GetVkFormat() == VK_FORMAT_B8G8R8A8_UNORM;
        readback.buffer = VulkanContext::Get().CreateBuffer(readback.size, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

        VulkanContext::TransitionImage(m_CommandBuffer, colour->GetImage(), VK_IMAGE_ASPECT_COLOR_BIT,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy copy = {};
        copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copy.imageExtent = { static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y), 1 };
        vkCmdCopyImageToBuffer(m_CommandBuffer, colour->GetImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               readback.buffer.buffer, 1, &copy);
        VulkanContext::TransitionImage(m_CommandBuffer, colour->GetImage(), VK_IMAGE_ASPECT_COLOR_BIT,
                                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        auto barrier = VkStruct<VkMemoryBarrier2>(VK_STRUCTURE_TYPE_MEMORY_BARRIER_2);
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        auto dependency = VkStruct<VkDependencyInfo>(VK_STRUCTURE_TYPE_DEPENDENCY_INFO);
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(m_CommandBuffer, &dependency);

        m_Readbacks.push_back(readback);
    }

    void VulkanRenderer::CompleteReadbacks(const FrameResources& frame)
    {
        if (m_Readbacks.empty())
        {
            return;
        }

        // Stalls, but readbacks are rare and have to be complete when this frame ends.
        auto& context = VulkanContext::Get();
        VK_CHECK(vkWaitForFences(context.GetDevice(), 1, &frame.complete, VK_TRUE, UINT64_MAX));
        for (const auto& readback : m_Readbacks)
        {
            auto& pixels = *readback.pixels;
            pixels.assign(readback.buffer.mapped, readback.buffer.mapped + readback.size);
            if (readback.swapRedBlue)
            {
                for (size_t i = 0; i < pixels.size(); i += 4)
                {
                    std::swap(pixels[i], pixels[i + 2]);
                }
            }
            context.DestroyBuffer(readback.buffer);
        }
        m_Readbacks.clear();
    }

    void VulkanRenderer::RecordAndPresent(FrameResources& frame, const uint32_t imageIndex)
    {
        auto& context = VulkanContext::Get();
        const auto device = context.GetDevice();

        ++m_FrameNumber;
        m_ImageIndex = imageIndex;
        VK_CHECK(vkResetCommandPool(device, frame.commandPool, 0));
        frame.uniformBuffer = 0;
        frame.uniformOffset = 0;

        m_CommandBuffer = frame.commandBuffer;
        auto beginInfo = VkStruct<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK(vkBeginCommandBuffer(m_CommandBuffer, &beginInfo));

        VulkanContext::TransitionImage(m_CommandBuffer, m_Images[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT,
                                       VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VulkanContext::TransitionImage(m_CommandBuffer, m_DepthImage, VK_IMAGE_ASPECT_DEPTH_BIT,
                                       VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
        m_ClearSwapchain = true;
        m_Target = nullptr;
        m_Scissor.reset();

        Renderer::Render();

        if (m_ClearSwapchain)
        {
            BeginPass();
        }
        EndPass();

        VulkanContext::TransitionImage(m_CommandBuffer, m_Images[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT,
                                       VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        VK_CHECK(vkEndCommandBuffer(m_CommandBuffer));

        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        auto submitInfo = VkStruct<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &frame.imageAcquired;
        submitInfo.pWaitDstStageMask = &waitStage;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &m_CommandBuffer;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &m_RenderComplete[imageIndex];

        auto presentInfo = VkStruct<VkPresentInfoKHR>(VK_STRUCTURE_TYPE_PRESENT_INFO_KHR);
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &m_RenderComplete[imageIndex];
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &m_Swapchain;
        presentInfo.pImageIndices = &imageIndex;

        const auto guard = std::lock_guard(context.GetQueueMutex());
        VK_CHECK(vkResetFences(device, 1, &frame.complete));
        VK_CHECK(vkQueueSubmit(context.GetQueue(), 1, &submitInfo, frame.complete));
        frame.submitted = context.OnFrameSubmitted();

        const VkResult presented = vkQueuePresentKHR(context.GetQueue(), &presentInfo);
        if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR)
        {
            m_SwapchainStale = true;
        }
        else
        {
            VK_CHECK(presented);
        }
    }

    void VulkanRenderer::ResetRenderState()
    {
        Renderer::ResetRenderState();
        m_Viewport.reset();
        m_InstanceUniforms = nullptr;
        m_SharedUniforms = nullptr;
    }

    math::IntVec2 VulkanRenderer::GetTargetSize() const
    {
        return m_Target ? m_Target->GetSize() : math::IntVec2(static_cast<int>(m_Extent.width), static_cast<int>(m_Extent.height));
    }

    VkFormat VulkanRenderer::GetColourFormat() const
    {
        if (!m_Target)
        {
            return SwapchainFormat;
        }
        return m_Target->GetColour() ? m_Target->GetColour()->GetVkFormat() : VK_FORMAT_UNDEFINED;
    }

    VkFormat VulkanRenderer::GetDepthFormat() const
    {
        if (!m_Target)
        {
            return SwapchainDepthFormat;
        }
        return m_Target->GetDepth() ? m_Target->GetDepth()->GetVkFormat() : VK_FORMAT_UNDEFINED;
    }

    void VulkanRenderer::BeginTarget(FrameBuffer* target)
    {
        EndPass();
        m_Target = target;
        m_Scissor.reset();

        if (const auto& colour = target->GetColour())
        {
            VulkanContext::TransitionImage(m_CommandBuffer, colour->GetImage(), VK_IMAGE_ASPECT_COLOR_BIT,
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        }
        if (const auto& depth = target->GetDepth())
        {
            VulkanContext::TransitionImage(m_CommandBuffer, depth->GetImage(), VK_IMAGE_ASPECT_DEPTH_BIT,
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
        }
        BeginPass();
    }

    void VulkanRenderer::EndTarget()
    {
        EndPass();
        if (const auto& colour = m_Target->GetColour())
        {
            VulkanContext::TransitionImage(m_CommandBuffer, colour->GetImage(), VK_IMAGE_ASPECT_COLOR_BIT,
                                           VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        if (const auto& depth = m_Target->GetDepth())
        {
            VulkanContext::TransitionImage(m_CommandBuffer, depth->GetImage(), VK_IMAGE_ASPECT_DEPTH_BIT,
                                           VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        m_Target = nullptr;
        m_Scissor.reset();
    }

    void VulkanRenderer::BeginPass()
    {
        if (m_InPass)
        {
            return;
        }

        VulkanContext::Barrier(m_CommandBuffer);
        const bool clear = m_Target ? m_Target->ConsumeClear() : std::exchange(m_ClearSwapchain, false);

        auto colour = VkStruct<VkRenderingAttachmentInfo>(VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO);
        colour.imageView = m_Target ? m_Target->GetColourView() : m_ImageViews[m_ImageIndex];
        colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colour.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        VkRenderingAttachmentInfo depth = colour;
        depth.imageView = m_Target ? m_Target->GetDepthView() : m_DepthView;
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth.clearValue.depthStencil = { 1.f, 0 };

        const auto size = GetTargetSize();
        auto info = VkStruct<VkRenderingInfo>(VK_STRUCTURE_TYPE_RENDERING_INFO);
        info.renderArea.extent = { static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y) };
        info.layerCount = 1;
        info.colorAttachmentCount = colour.imageView ? 1 : 0;
        info.pColorAttachments = &colour;
        info.pDepthAttachment = depth.imageView ? &depth : nullptr;
        vkCmdBeginRendering(m_CommandBuffer, &info);
        m_InPass = true;
    }

    void VulkanRenderer::EndPass()
    {
        if (m_InPass)
        {
            vkCmdEndRendering(m_CommandBuffer);
            m_InPass = false;
        }
    }

    void VulkanRenderer::Clear(const bool colour, const bool depth, const math::Vec4& value)
    {
        BeginPass();

        std::vector<VkClearAttachment> attachments;
        if (colour && GetColourFormat() != VK_FORMAT_UNDEFINED)
        {
            VkClearAttachment attachment = {};
            attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            attachment.clearValue.color = { { value.x, value.y, value.z, value.w } };
            attachments.push_back(attachment);
        }
        if (depth && GetDepthFormat() != VK_FORMAT_UNDEFINED)
        {
            VkClearAttachment attachment = {};
            attachment.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            attachment.clearValue.depthStencil = { 1.f, 0 };
            attachments.push_back(attachment);
        }
        if (attachments.empty())
        {
            return;
        }

        const auto size = GetTargetSize();
        const VkClearRect rect = { { { 0, 0 }, { static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y) } }, 0, 1 };
        vkCmdClearAttachments(m_CommandBuffer, static_cast<uint32_t>(attachments.size()), attachments.data(), 1, &rect);
    }

    void VulkanRenderer::Draw(MaterialState& material, const VertexBuffer& vertexBuffer, const uint32_t count, const bool indexed, const uint32_t firstIndex)
    {
        const auto resources = std::static_pointer_cast<MaterialPlatformResources>(material.GetPlatformResources());
        if (count == 0 || !resources->IsValid() || !m_InstanceUniforms)
        {
            return;
        }

        const auto& layout = resources->GetLayout(material);
        if (layout.sharedSetLayout && !SPARK_VERIFY(m_SharedUniforms))
        {
            return;
        }

        BeginPass();
        vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          resources->GetPipeline(material, vertexBuffer, GetColourFormat(), GetDepthFormat()));

        const auto size = GetTargetSize();
        const RenderViewport viewport = m_Viewport.value_or(RenderViewport{ 0, 0, size.x, size.y });
        const VkViewport vkViewport = {
            static_cast<float>(viewport.x), static_cast<float>(viewport.y + viewport.height),
            static_cast<float>(viewport.width), -static_cast<float>(viewport.height),
            0.f, 1.f
        };
        vkCmdSetViewport(m_CommandBuffer, 0, 1, &vkViewport);

        VkRect2D scissor = { { 0, 0 }, { static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y) } };
        if (m_Scissor)
        {
            const int left = std::clamp(m_Scissor->topLeft.x, 0, size.x);
            const int top = std::clamp(m_Scissor->topLeft.y, 0, size.y);
            const int right = std::clamp(m_Scissor->topLeft.x + m_Scissor->size.x, left, size.x);
            const int bottom = std::clamp(m_Scissor->topLeft.y + m_Scissor->size.y, top, size.y);
            scissor = { { left, top }, { static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) } };
        }
        vkCmdSetScissor(m_CommandBuffer, 0, 1, &scissor);

        const auto& rs = material.GetRenderState();
        vkCmdSetCullMode(m_CommandBuffer, rs.cullMode == CullMode::Back ? VK_CULL_MODE_BACK_BIT
            : rs.cullMode == CullMode::Front ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE);
        vkCmdSetFrontFace(m_CommandBuffer, m_Target && m_Target->IsCube() ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE);

        VkCompareOp compare = VK_COMPARE_OP_ALWAYS;
        switch (rs.depthComp)
        {
            case DepthCompare::Less: compare = VK_COMPARE_OP_LESS; break;
            case DepthCompare::LessEqual: compare = VK_COMPARE_OP_LESS_OR_EQUAL; break;
            case DepthCompare::Equal: compare = VK_COMPARE_OP_EQUAL; break;
            case DepthCompare::Greater: compare = VK_COMPARE_OP_GREATER; break;
            case DepthCompare::GreaterEqual: compare = VK_COMPARE_OP_GREATER_OR_EQUAL; break;
            case DepthCompare::None: break;
        }
        vkCmdSetDepthTestEnable(m_CommandBuffer, rs.depthComp != DepthCompare::None);
        vkCmdSetDepthWriteEnable(m_CommandBuffer, rs.depthWrite);
        vkCmdSetDepthCompareOp(m_CommandBuffer, compare);

        const auto* depthTarget = m_Target ? m_Target->GetDepth().get() : nullptr;
        VkDescriptorSet sets[2] = {};
        uint32_t setCount = 0;
        uint32_t offsets[3] = {};
        uint32_t offsetCount = 0;
        sets[setCount++] = m_InstanceUniforms->GetDescriptorSet(depthTarget, offsets, offsetCount);
        if (layout.sharedSetLayout)
        {
            sets[setCount++] = m_SharedUniforms->GetDescriptorSet(depthTarget, offsets, offsetCount);
        }
        vkCmdBindDescriptorSets(m_CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, layout.pipelineLayout, 0, setCount, sets,
                                offsetCount, offsets);

        if (indexed)
        {
            vkCmdDrawIndexed(m_CommandBuffer, count, 1, firstIndex, 0, 0);
        }
        else
        {
            vkCmdDraw(m_CommandBuffer, count, 1, 0, 0);
        }
    }

    VkDescriptorBufferInfo VulkanRenderer::AllocateUniforms(const std::vector<uint8_t>& data)
    {
        auto& context = VulkanContext::Get();
        auto& frame = m_FrameResources[(m_FrameNumber - 1) % FrameCount];
        SPARK_ASSERT(data.size() <= UniformBufferSize);

        const VkDeviceSize alignment = context.GetLimits().minUniformBufferOffsetAlignment;
        VkDeviceSize offset = (frame.uniformOffset + alignment - 1) / alignment * alignment;
        if (offset + data.size() > UniformBufferSize)
        {
            ++frame.uniformBuffer;
            offset = 0;
        }
        if (frame.uniformBuffer == frame.uniformBuffers.size())
        {
            frame.uniformBuffers.push_back(context.CreateBuffer(UniformBufferSize, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT));
        }

        const auto& buffer = frame.uniformBuffers[frame.uniformBuffer];
        memcpy(buffer.mapped + offset, data.data(), data.size());
        frame.uniformOffset = offset + data.size();
        return { buffer.buffer, offset, data.size() };
    }

    const TextureResource& VulkanRenderer::GetDummyTexture(const bool depth, const bool cube)
    {
        auto& resource = m_DummyTextures[(depth ? 1 : 0) + (cube ? 2 : 0)];
        if (!resource)
        {
            const auto format = depth ? asset::texture::Format::Depth32 : asset::texture::Format::RGBA8;
            const auto texture = cube ? asset::Texture::CreateCube(1, format, asset::texture::Usage::Read)
                                      : asset::Texture::Create(1, 1, format, asset::texture::Usage::Read);
            resource = std::make_shared<TextureResource>(*texture);
            resource->CreatePlatformResources();
        }
        return *resource;
    }

    void VulkanRenderer::BeginDebugEvent(const char* name)
    {
        if (m_BeginLabel)
        {
            auto label = VkStruct<VkDebugUtilsLabelEXT>(VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT);
            label.pLabelName = name;
            m_BeginLabel(m_CommandBuffer, &label);
        }
    }

    void VulkanRenderer::EndDebugEvent()
    {
        if (m_EndLabel)
        {
            m_EndLabel(m_CommandBuffer);
        }
    }
}

#endif
