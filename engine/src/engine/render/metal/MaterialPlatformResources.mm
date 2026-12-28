#include "MaterialPlatformResources.h"

#include <engine/asset/shader/ast/NameGenerator.h>
#include <engine/asset/shader/ast/ShaderCompileContext.h>

#if METAL_RENDERER
#include "engine/render/metal/MetalRenderer.h"
#include "engine/asset/shader/compiler/ShaderCompiler.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "TextureResource.h"
#import <Metal/Metal.h>
#include "engine/profiling/Profiler.h"
#import "engine/render/metal/MetalTypeUtil.h"

namespace se::render
{
    std::shared_ptr<MaterialPlatformResources> MaterialPlatformResources::Create()
    {
        return std::make_shared<metal::MaterialPlatformResources>();
    }
}

namespace se::render::metal
{
    void MaterialPlatformResources::Bind()
    {
        auto renderer = Renderer::Get<MetalRenderer>();
        auto commandEncoder = (id<MTLRenderCommandEncoder>)renderer->GetCurrentCommandEncoder();
        if (m_RenderPipelineState)
        {
            [commandEncoder setRenderPipelineState:m_RenderPipelineState];
        }
    }

    void MaterialPlatformResources::CreatePlatformResources(const std::string& vert,
                                                            const std::string& frag,
                                                            const render::RenderState& rs,
                                                            asset::texture::Format colorFormat,
                                                            asset::texture::Format depthFormat)
    {
        SPARK_PROFILE_FUNCTION();

        auto device = Renderer::Get<metal::MetalRenderer>()->GetDevice();

#if SPARK_EDITOR
        m_CompileError.clear();
#endif
        const auto fail = [&](NSError* error)
        {
            const std::string message = error ? [[error localizedDescription] UTF8String] : "Unknown Metal error";
            debug::Log::Error("Failed to compile shader!\nError(s):\n{}", message);
#if SPARK_EDITOR
            m_CompileError = message;
#else
            SPARK_ASSERT(false);
#endif
        };

        NSError* error = nullptr;
        id<MTLLibrary> vertLibrary = [device newLibraryWithSource:[[NSString alloc] initWithUTF8String:vert.c_str()]
                                            options:nullptr
                                            error:&error];
        if (!vertLibrary)
        {
            fail(error);
            return;
        }

        id<MTLLibrary> fragLibrary = [device newLibraryWithSource:[[NSString alloc] initWithUTF8String:frag.c_str()]
                                                          options:nullptr
                                                            error:&error];
        if (!fragLibrary)
        {
            fail(error);
            [vertLibrary release];
            return;
        }

        id<MTLFunction> vertexFn = [vertLibrary newFunctionWithName:[[NSString alloc] initWithUTF8String:"vertexMain"]];
        id<MTLFunction> fragFn = [fragLibrary newFunctionWithName:[[NSString alloc] initWithUTF8String:"fragmentMain"]];

        MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
        [desc setVertexFunction:vertexFn];
        [desc setFragmentFunction:fragFn];

        if (colorFormat != se::asset::texture::Format::None)
        {
            MTLRenderPipelineColorAttachmentDescriptor* colorAttachment = [[desc colorAttachments] objectAtIndexedSubscript:0];
            [colorAttachment setPixelFormat:TextureFormatToMetalFormat(colorFormat)];
            [colorAttachment setBlendingEnabled:rs.dstBlend != BlendMode::None];
            [colorAttachment setSourceRGBBlendFactor:BlendModeToMtl(rs.srcBlend)];
            [colorAttachment setDestinationRGBBlendFactor:BlendModeToMtl(rs.dstBlend)];
        }
        else
        {
            MTLRenderPipelineColorAttachmentDescriptor* colorAttachment = [[desc colorAttachments] objectAtIndexedSubscript:0];
            [colorAttachment setPixelFormat:MTLPixelFormatInvalid];
        }

        if (depthFormat != se::asset::texture::Format::None)
        {
            [desc setDepthAttachmentPixelFormat:TextureFormatToMetalFormat(depthFormat)];
        }
        else
        {
            [desc setDepthAttachmentPixelFormat:MTLPixelFormatInvalid];
        }

        id<MTLRenderPipelineState> pipelineState = [device newRenderPipelineStateWithDescriptor:desc error:&error];
        if (pipelineState)
        {
            [m_RenderPipelineState release];
            m_RenderPipelineState = pipelineState;
        }
        else
        {
            fail(error);
        }

        [vertexFn release];
        [fragFn release];
        [desc release];
        [vertLibrary release];
        [fragLibrary release];
    }

    void MaterialPlatformResources::DestroyPlatformResources()
    {
        [m_RenderPipelineState release];
        m_RenderPipelineState = nullptr;
    }

    void MaterialPlatformResources::ApplyDepthStencil(const render::RenderState& rs)
    {
        if (!m_DepthStencilState)
        {
            auto device = Renderer::Get<metal::MetalRenderer>()->GetDevice();

            MTLDepthStencilDescriptor* depthStencilDesc = [[MTLDepthStencilDescriptor alloc] init];
            [depthStencilDesc setDepthCompareFunction:DepthCompareToMtl(rs.depthComp)];
            [depthStencilDesc setDepthWriteEnabled:rs.depthWrite];
            m_DepthStencilState = [device newDepthStencilStateWithDescriptor:depthStencilDesc];
            [depthStencilDesc release];
        }

        auto commandEncoder = (id<MTLRenderCommandEncoder>)Renderer::Get<MetalRenderer>()->GetCurrentCommandEncoder();
        [commandEncoder setDepthStencilState:m_DepthStencilState];
    }

    MTLCullMode CullModeToMTLCullMode(CullMode mode)
    {
        switch (mode)
        {
            case CullMode::Back:
                return MTLCullModeBack;
            case CullMode::Front:
                return MTLCullModeFront;
            case CullMode::None:
                return MTLCullModeNone;
        }
    }

    void MaterialPlatformResources::ApplyCullMode(CullMode cull)
    {
        auto commandEncoder = (id<MTLRenderCommandEncoder>)Renderer::Get<MetalRenderer>()->GetCurrentCommandEncoder();
        [commandEncoder setCullMode:CullModeToMTLCullMode(cull)];
    }

    void MaterialPlatformResources::ApplyBlendMode(BlendMode, BlendMode)
    {
        // nothing to do here. Has to be done as part of the pipeline state creation.
    }
}

#endif
