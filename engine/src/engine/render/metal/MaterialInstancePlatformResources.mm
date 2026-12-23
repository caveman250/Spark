#include "MaterialInstancePlatformResources.h"

#import <Metal/Metal.h>
#include "engine/profiling/Profiler.h"
#include "MaterialPlatformResources.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/asset/shader/ast/SharedBindings.h"
#include "engine/render/MaterialState.h"
#include "engine/render/Renderer.h"
#include "engine/asset/AssetReference.h"
#include "engine/render/metal/MetalRenderer.h"

#if METAL_RENDERER

namespace se::render
{
    std::shared_ptr<MaterialInstancePlatformResources> MaterialInstancePlatformResources::Create(const MaterialState& material, const UniformScope scope)
    {
        auto platformResources = std::make_shared<metal::MaterialInstancePlatformResources>();
        platformResources->m_Scope = scope;
        platformResources->CreatePlatformResources(material);
        return platformResources;
    }
}

namespace se::render::metal
{
    void MaterialInstancePlatformResources::Bind(const render::VertexBuffer& vb)
    {
        auto renderer = Renderer::Get<MetalRenderer>();
        auto commandEncoder = (id<MTLRenderCommandEncoder>)renderer->GetCurrentCommandEncoder();
        auto device = (id<MTLDevice>)renderer->GetDevice();

        const bool shared = m_Scope == UniformScope::Shared;
        const size_t textureSlotOffset = shared ? asset::shader::ast::SharedTextureSlotOffset : 0;
        for (size_t i = 0; i < m_BoundTextures.size(); ++i)
        {
            if (m_BoundTextures[i])
            {
                m_BoundTextures[i]->Bind(textureSlotOffset + i);
            }
        }

        const size_t frame = renderer->GetRenderFrameIndex();

        if (m_VertexUniformsSize > 0 && !m_VertexUniformBufferGpu[frame])
        {
            m_VertexUniformBufferGpu[frame] = [device newBufferWithLength:m_VertexUniformsSize options:MTLStorageModeShared];
        }

        if (m_VertexUniformsStale[frame])
        {
            memcpy([m_VertexUniformBufferGpu[frame] contents], m_VertexUniformBufferCpu, m_VertexUniformsSize);
            m_VertexUniformsStale[frame] = false;
        }
        if (m_VertexUniformBufferGpu[frame])
        {
            [commandEncoder setVertexBuffer:m_VertexUniformBufferGpu[frame] offset:0 atIndex:vb.GetVertexStreams().size()];
        }

        if (m_FragmentUniformsSize > 0 && !m_FragmentUniformBufferGpu[frame])
        {
            m_FragmentUniformBufferGpu[frame] = [device newBufferWithLength:m_FragmentUniformsSize options:MTLStorageModeShared];
        }

        if (m_FragmentUniformsStale[frame])
        {
            memcpy([m_FragmentUniformBufferGpu[frame] contents], m_FragmentUniformBufferCpu, m_FragmentUniformsSize);
            m_FragmentUniformsStale[frame] = false;
        }
        if (m_FragmentUniformBufferGpu[frame])
        {
            [commandEncoder setFragmentBuffer:m_FragmentUniformBufferGpu[frame] offset:0 atIndex:shared ? asset::shader::ast::SharedUniformBinding : 0];
        }
    }

    void MaterialInstancePlatformResources::CreatePlatformResources(const MaterialState& material)
    {
        SPARK_PROFILE_FUNCTION();

        const bool shared = m_Scope == UniformScope::Shared;
        auto vertUniforms = material.GetVertUniforms();
        for (const auto& [name, uniform] : vertUniforms)
        {
            if (uniform.shared == shared && !m_VertexUniformOffsets.contains(name))
            {
                auto varSize = asset::shader::ast::TypeUtil::GetTypePaddedSize(uniform.var.type);
                auto alignment = asset::shader::ast::TypeUtil::GetTypeMetalAlignment(uniform.var.type);
                if (alignment == 0)
                {
                    continue;
                }
                int remainder = m_VertexUniformsSize % static_cast<int>(alignment);
                if (remainder > 0)
                {
                    m_VertexUniformsSize += (alignment - remainder);
                }
                m_VertexUniformOffsets[name] = m_VertexUniformsSize;
                if (uniform.var.arraySizeConstant > 0)
                {
                    varSize *= uniform.var.arraySizeConstant;
                }

                m_VertexUniformsSize += varSize;
            }

        }
        m_VertexUniformBufferCpu = static_cast<uint8_t*>(malloc(m_VertexUniformsSize));

        auto fragUniforms = material.GetFragUniforms();
        for (const auto& [name, uniform] : fragUniforms)
        {
            if (uniform.shared == shared && !m_FragmentUniformOffsets.contains(name))
            {
                auto varSize = asset::shader::ast::TypeUtil::GetTypePaddedSize(uniform.var.type);
                auto alignment = asset::shader::ast::TypeUtil::GetTypeMetalAlignment(uniform.var.type);
                if (alignment == 0)
                {
                    continue;
                }
                int remainder = m_FragmentUniformsSize % static_cast<int>(alignment);
                if (remainder > 0)
                {
                    m_FragmentUniformsSize += (alignment - remainder);
                }
                m_FragmentUniformOffsets[name] = m_FragmentUniformsSize;
                if (uniform.var.arraySizeConstant > 0)
                {
                    varSize *= uniform.var.arraySizeConstant;
                }

                m_FragmentUniformsSize += varSize;
            }
        }
        m_FragmentUniformBufferCpu = static_cast<uint8_t*>(malloc(m_FragmentUniformsSize));

        size_t nextTextureSlot = 0;
        for (const auto& [name, uniform] : fragUniforms)
        {
            const bool isDepth = uniform.var.type == asset::shader::ast::AstType::Sampler2DDepth
                || uniform.var.type == asset::shader::ast::AstType::SamplerCubeDepth;
            const bool isCube = uniform.var.type == asset::shader::ast::AstType::SamplerCubeDepth;
            if (uniform.shared != shared || (uniform.var.type != asset::shader::ast::AstType::Sampler2D && !isDepth))
            {
                continue;
            }

            TextureSlot slot;
            slot.first = nextTextureSlot;
            slot.count = uniform.var.arraySizeConstant > 0 ? static_cast<size_t>(uniform.var.arraySizeConstant) : 1;
            slot.depth = isDepth;
            slot.cube = isCube;
            m_TextureSlots[name] = slot;
            nextTextureSlot += slot.count;
        }

        m_BoundTextures.assign(nextTextureSlot, nullptr);
        m_BoundTextureIsDepth.assign(nextTextureSlot, false);
        for (const auto& slot : m_TextureSlots | std::views::values)
        {
            for (size_t i = 0; i < slot.count; ++i)
            {
                m_BoundTextureIsDepth[slot.first + i] = slot.depth;
            }
        }
    }

    void MaterialInstancePlatformResources::DestroyPlatformResources()
    {
        delete m_VertexUniformBufferCpu;
        m_VertexUniformBufferCpu = nullptr;
        delete m_FragmentUniformBufferCpu;
        m_FragmentUniformBufferCpu = nullptr;
        for (auto buffer : m_VertexUniformBufferGpu)
        {
            [buffer release];
        }
        for (auto buffer : m_FragmentUniformBufferGpu)
        {
            [buffer release];
        }
    }

    void MaterialInstancePlatformResources::SetUniformInternal(const std::string& name,
                                                                                   asset::shader::ast::AstType type,
                                                                                   int count,
                                                                                   const void* value,
                                                                                   const MaterialState&)
    {
        switch (type)
        {
        case asset::shader::ast::AstType::Sampler2D:
        case asset::shader::ast::AstType::Sampler2DReference:
        {
            const auto slotIt = m_TextureSlots.find(name);
            if (slotIt == m_TextureSlots.end())
            {
                break;
            }

            const TextureSlot& slot = slotIt->second;
            SPARK_ASSERT(static_cast<size_t>(count) <= slot.count, "More textures set than the shader declares for this uniform.");
            for (int i = 0; i < count && static_cast<size_t>(i) < slot.count; ++i)
            {
                std::shared_ptr<asset::Texture> texture = nullptr;
                if (type == asset::shader::ast::AstType::Sampler2D)
                {
                    texture = static_cast<const std::shared_ptr<asset::Texture>*>(value)[i];
                }
                else
                {
                    const auto& textureRef = static_cast<const asset::AssetReference<asset::Texture>*>(value)[i];
                    if (textureRef.IsSet())
                    {
                        texture = textureRef.GetAsset();
                    }
                }

                std::shared_ptr<render::TextureResource> resource = nullptr;
                if (texture)
                {
                    const bool textureIsDepth = texture->GetFormat() == asset::texture::Format::Depth16;
                    if (textureIsDepth != slot.depth || texture->IsCube() != slot.cube)
                    {
                        debug::Log::Error("MaterialInstance::SetUniform - Texture type mismatch for '{}': shader expects a {}{} texture.",
                                          name, slot.depth ? "depth" : "colour", slot.cube ? " cube" : " 2D");
                    }
                    else
                    {
                        resource = Renderer::Get<Renderer>()->Resolve(texture->GetPlatformResource());
                    }
                }

                m_BoundTextures[slot.first + i] = resource;
            }
            break;
        }
        case asset::shader::ast::AstType::Invalid:
        {
            debug::Log::Error("MaterialInstance::SetUniform - Unhandled uniform type {}", asset::shader::ast::TypeUtil::TypeToMtl(type));
            break;
        }
        default:
        {
            if (m_VertexUniformOffsets.contains(name))
            {
                for (int i = 0; i < count; ++i)
                {
                    size_t typeSize = asset::shader::ast::TypeUtil::GetTypeSize(type);
                    size_t paddedSize = asset::shader::ast::TypeUtil::GetTypePaddedSize(type);
                    size_t padding = paddedSize - typeSize;
                    size_t offset = m_VertexUniformOffsets[name] + paddedSize * i;
                    memcpy(m_VertexUniformBufferCpu + offset, (uint8_t*)value + typeSize * i, asset::shader::ast::TypeUtil::GetTypeSize(type));
                    if (padding > 0)
                    {
                        memset(m_VertexUniformBufferCpu + offset + typeSize, 0, padding);
                    }
                }

                std::ranges::fill(m_VertexUniformsStale, true);
            }
            if (m_FragmentUniformOffsets.contains(name))
            {
                for (int i = 0; i < count; ++i)
                {
                    size_t typeSize = asset::shader::ast::TypeUtil::GetTypeSize(type);
                    size_t paddedSize = asset::shader::ast::TypeUtil::GetTypePaddedSize(type);
                    size_t padding = paddedSize - typeSize;
                    size_t offset = m_FragmentUniformOffsets[name] + paddedSize * i;
                    memcpy(m_FragmentUniformBufferCpu + offset, (uint8_t*)value + typeSize * i, typeSize);
                    if (padding > 0)
                    {
                        memset(m_FragmentUniformBufferCpu + offset + typeSize, 0, padding);
                    }
                }

                std::ranges::fill(m_FragmentUniformsStale, true);
            }

            break;
        }
        }
    }
}

#endif
