#include "MaterialInstancePlatformResources.h"

#if VULKAN_RENDERER

#include "MaterialPlatformResources.h"
#include "TextureResource.h"
#include "VulkanContext.h"
#include "VulkanRenderer.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/asset/texture/Texture.h"
#include "engine/render/MaterialState.h"
#include <cstring>

namespace se::render
{
    std::shared_ptr<MaterialInstancePlatformResources> MaterialInstancePlatformResources::Create(const MaterialState& material, const UniformScope scope)
    {
        auto platformResources = std::make_shared<vulkan::MaterialInstancePlatformResources>();
        platformResources->m_Scope = scope;
        platformResources->CreatePlatformResources(material);
        return platformResources;
    }
}

namespace se::render::vulkan
{
    void MaterialInstancePlatformResources::Bind(const render::VertexBuffer&)
    {
        auto* renderer = Renderer::Get<VulkanRenderer>();
        if (m_Scope == UniformScope::Shared)
        {
            renderer->SetSharedUniforms(this);
        }
        else
        {
            renderer->SetInstanceUniforms(this);
        }
    }

    void MaterialInstancePlatformResources::CreatePlatformResources(const MaterialState& material)
    {
        const auto materialResources = std::static_pointer_cast<MaterialPlatformResources>(material.GetPlatformResources());
        const auto& layout = materialResources->GetLayout(material);

        const bool shared = m_Scope == UniformScope::Shared;
        if (shared)
        {
            AddBlock(SharedBlockBinding, layout.sharedBlock);
            m_SetLayout = layout.sharedSetLayout;
        }
        else
        {
            AddBlock(VertexBlockBinding, layout.vertexBlock);
            AddBlock(FragmentBlockBinding, layout.fragmentBlock);
            m_SetLayout = layout.instanceSetLayout;
        }

        for (const auto& [name, sampler] : shared ? layout.sharedSamplers : layout.samplers)
        {
            m_Textures[name] = { sampler, std::vector<std::shared_ptr<render::TextureResource>>(sampler.count) };
        }
    }

    void MaterialInstancePlatformResources::AddBlock(const uint32_t binding, const BlockLayout& layout)
    {
        if (layout.size > 0)
        {
            const auto alignment = static_cast<uint32_t>(VulkanContext::Get().GetLimits().minUniformBufferOffsetAlignment);
            const auto offset = (static_cast<uint32_t>(m_Data.size()) + alignment - 1) / alignment * alignment;
            m_Blocks.push_back({ binding, layout, offset });
            m_Data.resize(offset + layout.size, 0);
        }
    }

    void MaterialInstancePlatformResources::DestroyPlatformResources()
    {
        ReleaseSets();
        m_Blocks.clear();
        m_Data.clear();
        m_Textures.clear();
        m_DepthTextures.clear();
    }

    void MaterialInstancePlatformResources::ReleaseSets()
    {
        for (const auto& cached : m_Sets)
        {
            VulkanContext::Get().DeferDestroy([descriptors = cached.descriptors]
            {
                VulkanContext::Get().FreeDescriptorSet(descriptors);
            });
        }
        m_Sets.clear();
    }

    void MaterialInstancePlatformResources::SetUniformInternal(const std::string& name,
                                                               const asset::shader::ast::AstType type,
                                                               const int count,
                                                               const void* value,
                                                               const MaterialState&)
    {
        using asset::shader::ast::AstType;
        if (type == AstType::Sampler2D || type == AstType::Sampler2DReference)
        {
            SetTextures(name, type, count, value);
            return;
        }

        const size_t typeSize = asset::shader::ast::TypeUtil::GetTypeSize(type);
        const auto* source = static_cast<const uint8_t*>(value);
        for (auto& block : m_Blocks)
        {
            const auto member = block.layout.members.find(name);
            if (member == block.layout.members.end())
            {
                continue;
            }

            for (uint32_t i = 0; i < static_cast<uint32_t>(count) && i < member->second.count; ++i)
            {
                uint8_t* dest = m_Data.data() + block.offset + member->second.offset + member->second.arrayStride * i;
                if (type == AstType::Mat3)
                {
                    for (int column = 0; column < 3; ++column)
                    {
                        memcpy(dest + 16 * column, source + typeSize * i + sizeof(math::Vec3) * column, sizeof(math::Vec3));
                    }
                }
                else
                {
                    memcpy(dest, source + typeSize * i, typeSize);
                }
            }
            m_UploadedFrame = 0;
        }
    }

    void MaterialInstancePlatformResources::SetTextures(const std::string& name, const asset::shader::ast::AstType type,
                                                        const int count, const void* value)
    {
        const auto it = m_Textures.find(name);
        if (it == m_Textures.end())
        {
            return;
        }

        auto& [sampler, resources] = it->second;
        const auto previous = resources;
        for (int i = 0; i < count && static_cast<size_t>(i) < resources.size(); ++i)
        {
            std::shared_ptr<asset::Texture> texture = nullptr;
            if (type == asset::shader::ast::AstType::Sampler2D)
            {
                texture = static_cast<const std::shared_ptr<asset::Texture>*>(value)[i];
            }
            else if (const auto& reference = static_cast<const asset::AssetReference<asset::Texture>*>(value)[i]; reference.IsSet())
            {
                texture = reference.GetAsset();
            }

            resources[i] = nullptr;
            if (!texture)
            {
                continue;
            }

            if (asset::texture::IsDepthFormat(texture->GetFormat()) != sampler.depth || texture->IsCube() != sampler.cube)
            {
                debug::Log::Error("MaterialInstance::SetUniform - Texture type mismatch for '{}'", name);
                continue;
            }
            resources[i] = Renderer::Get<VulkanRenderer>()->Resolve(texture->GetPlatformResource());
        }
        if (resources == previous)
        {
            return;
        }

        ReleaseSets();
        m_DepthTextures.clear();
        for (const auto& textures : m_Textures | std::views::values)
        {
            if (textures.sampler.depth)
            {
                for (const auto& resource : textures.resources)
                {
                    m_DepthTextures.push_back(resource.get());
                }
            }
        }
    }

    VkDescriptorSet MaterialInstancePlatformResources::GetDescriptorSet(const render::TextureResource* target,
                                                                        uint32_t* offsets, uint32_t& offsetCount)
    {
        auto* renderer = Renderer::Get<VulkanRenderer>();
        if (!m_Data.empty() && m_UploadedFrame != renderer->GetFrameNumber())
        {
            const auto allocation = renderer->AllocateUniforms(m_Data);
            m_Buffer = allocation.buffer;
            m_BufferOffset = static_cast<uint32_t>(allocation.offset);
            m_UploadedFrame = renderer->GetFrameNumber();
        }
        for (const auto& block : m_Blocks)
        {
            offsets[offsetCount++] = m_BufferOffset + block.offset;
        }

        const auto* excluded = target && std::ranges::find(m_DepthTextures, target) != m_DepthTextures.end() ? target : nullptr;
        for (const auto& cached : m_Sets)
        {
            if (cached.buffer == m_Buffer && cached.excluded == excluded)
            {
                return cached.descriptors.set;
            }
        }

        m_Sets.push_back({ m_Buffer, excluded, WriteSet(m_Buffer, excluded) });
        return m_Sets.back().descriptors.set;
    }

    DescriptorSet MaterialInstancePlatformResources::WriteSet(const VkBuffer buffer, const render::TextureResource* excluded)
    {
        auto* renderer = Renderer::Get<VulkanRenderer>();
        const auto descriptors = VulkanContext::Get().AllocateDescriptorSet(m_SetLayout);

        std::vector<VkWriteDescriptorSet> writes;
        std::vector<VkDescriptorBufferInfo> buffers;
        std::vector<VkDescriptorImageInfo> images;
        // the writes point into these, they mustn't reallocate.
        buffers.reserve(m_Blocks.size());
        size_t imageCount = 0;
        for (const auto& textures : m_Textures | std::views::values)
        {
            imageCount += textures.resources.size();
        }
        images.reserve(imageCount);

        auto write = VkStruct<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
        write.dstSet = descriptors.set;
        for (const auto& block : m_Blocks)
        {
            buffers.push_back({ buffer, 0, block.layout.size });
            write.dstBinding = block.binding;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            write.pBufferInfo = &buffers.back();
            write.pImageInfo = nullptr;
            writes.push_back(write);
        }

        const auto& context = VulkanContext::Get();
        for (const auto& [sampler, resources] : m_Textures | std::views::values)
        {
            const size_t first = images.size();
            for (const auto& resource : resources)
            {
                const auto& texture = resource && resource.get() != excluded ? static_cast<const TextureResource&>(*resource)
                                               : renderer->GetDummyTexture(sampler.depth, sampler.cube);
                images.push_back({ sampler.depth ? context.GetDepthSampler() : context.GetColourSampler(),
                                   texture.GetView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL });
            }
            write.dstBinding = sampler.binding;
            write.descriptorCount = static_cast<uint32_t>(resources.size());
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pBufferInfo = nullptr;
            write.pImageInfo = images.data() + first;
            writes.push_back(write);
        }

        vkUpdateDescriptorSets(context.GetDevice(), static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
        return descriptors;
    }
}

#endif
