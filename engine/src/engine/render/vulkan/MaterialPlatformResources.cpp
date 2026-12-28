#include "MaterialPlatformResources.h"

#if VULKAN_RENDERER

#include "VertexBuffer.h"
#include "VulkanContext.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/MaterialState.h"
#include <shaderc/shaderc.hpp>

namespace se::render
{
    std::shared_ptr<MaterialPlatformResources> MaterialPlatformResources::Create()
    {
        return std::make_shared<vulkan::MaterialPlatformResources>();
    }
}

namespace se::render::vulkan
{
    static VkShaderModule CompileShader(const std::string& source, const shaderc_shader_kind kind)
    {
        static const shaderc::Compiler compiler;
        shaderc::CompileOptions options;
        options.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_3);
        options.SetOptimizationLevel(shaderc_optimization_level_performance);

        const auto result = compiler.CompileGlslToSpv(source, kind, "material", options);
        if (result.GetCompilationStatus() != shaderc_compilation_status_success)
        {
            debug::Log::Error("Failed to compile shader!\nShader Text:\n{}\nError(s):\n{}", source, result.GetErrorMessage());
            SPARK_ASSERT(false);
            return VK_NULL_HANDLE;
        }

        auto info = VkStruct<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        info.codeSize = (result.cend() - result.cbegin()) * sizeof(uint32_t);
        info.pCode = result.cbegin();
        VkShaderModule module = VK_NULL_HANDLE;
        VK_CHECK(vkCreateShaderModule(VulkanContext::Get().GetDevice(), &info, nullptr, &module));
        return module;
    }

    static VkBlendFactor BlendModeToVk(const BlendMode mode)
    {
        switch (mode)
        {
            case BlendMode::Zero: return VK_BLEND_FACTOR_ZERO;
            case BlendMode::One: return VK_BLEND_FACTOR_ONE;
            case BlendMode::SrcColor: return VK_BLEND_FACTOR_SRC_COLOR;
            case BlendMode::OneMinusSrcColor: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
            case BlendMode::DstColor: return VK_BLEND_FACTOR_DST_COLOR;
            case BlendMode::OneMinusDstColor: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
            case BlendMode::SrcAlpha: return VK_BLEND_FACTOR_SRC_ALPHA;
            case BlendMode::OneMinusSrcAlpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            case BlendMode::DstAlpha: return VK_BLEND_FACTOR_DST_ALPHA;
            case BlendMode::OneMinusDstAlpha: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
            case BlendMode::None: break;
        }
        return VK_BLEND_FACTOR_ZERO;
    }

    void MaterialPlatformResources::CreatePlatformResources(const std::string& vert,
                                                            const std::string& frag,
                                                            const RenderState&,
                                                            asset::texture::Format,
                                                            asset::texture::Format)
    {
        SPARK_PROFILE_FUNCTION();
        m_VertexShader = CompileShader(vert, shaderc_vertex_shader);
        m_FragmentShader = CompileShader(frag, shaderc_fragment_shader);
    }

    void MaterialPlatformResources::DestroyPlatformResources()
    {
        std::vector<VkPipeline> pipelines;
        for (const auto pipeline : m_Pipelines | std::views::values)
        {
            pipelines.push_back(pipeline);
        }
        m_Pipelines.clear();
        m_Layout.reset();

        if (pipelines.empty() && !m_VertexShader && !m_FragmentShader)
        {
            return;
        }

        VulkanContext::Get().DeferDestroy([pipelines, vert = m_VertexShader, frag = m_FragmentShader]
        {
            const auto device = VulkanContext::Get().GetDevice();
            for (const auto pipeline : pipelines)
            {
                vkDestroyPipeline(device, pipeline, nullptr);
            }
            vkDestroyShaderModule(device, vert, nullptr);
            vkDestroyShaderModule(device, frag, nullptr);
        });
        m_VertexShader = VK_NULL_HANDLE;
        m_FragmentShader = VK_NULL_HANDLE;
    }

    const ProgramLayout& MaterialPlatformResources::GetLayout(const MaterialState& material)
    {
        if (!m_Layout)
        {
            m_Layout = BuildProgramLayout(material.GetVertUniforms(), material.GetFragUniforms());
        }
        return *m_Layout;
    }

    VkPipeline MaterialPlatformResources::GetPipeline(const MaterialState& material, const VertexBuffer& vertexBuffer,
                                                      const VkFormat colourFormat, const VkFormat depthFormat)
    {
        const auto& rs = material.GetRenderState();
        const bool lines = rs.drawMode == DrawMode::Lines;
        const uint64_t key = static_cast<uint64_t>(vertexBuffer.GetLayoutKey())
            | static_cast<uint64_t>(colourFormat) << 32
            | static_cast<uint64_t>(depthFormat) << 40
            | static_cast<uint64_t>(lines) << 48
            | static_cast<uint64_t>(rs.srcBlend) << 49
            | static_cast<uint64_t>(rs.dstBlend) << 53;
        if (const auto it = m_Pipelines.find(key); it != m_Pipelines.end())
        {
            return it->second;
        }

        SPARK_PROFILE_BEGIN_BLOCK("Create Pipeline");
        VkPipelineShaderStageCreateInfo stages[2] = {};
        stages[0] = VkStruct<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = m_VertexShader;
        stages[0].pName = "main";
        stages[1] = stages[0];
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = m_FragmentShader;

        std::vector<VkVertexInputBindingDescription> bindings;
        std::vector<VkVertexInputAttributeDescription> attributes;
        uint32_t location = 0;
        for (const auto& stream : vertexBuffer.GetVertexStreams() | std::views::values)
        {
            constexpr VkFormat floatFormats[] = { VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT };
            constexpr VkFormat intFormats[] = { VK_FORMAT_R32_SINT, VK_FORMAT_R32G32_SINT, VK_FORMAT_R32G32B32_SINT, VK_FORMAT_R32G32B32A32_SINT };
            bindings.push_back({ location, static_cast<uint32_t>(stream.stride * sizeof(float)), VK_VERTEX_INPUT_RATE_VERTEX });
            attributes.push_back({ location, location, (stream.IsInteger() ? intFormats : floatFormats)[stream.stride - 1], 0 });
            ++location;
        }

        auto vertexInput = VkStruct<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);
        vertexInput.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings.size());
        vertexInput.pVertexBindingDescriptions = bindings.data();
        vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
        vertexInput.pVertexAttributeDescriptions = attributes.data();

        auto inputAssembly = VkStruct<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);
        inputAssembly.topology = lines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        auto viewport = VkStruct<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;

        auto rasterization = VkStruct<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);
        rasterization.polygonMode = VK_POLYGON_MODE_FILL;
        rasterization.lineWidth = 1.f;

        auto multisample = VkStruct<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        auto depthStencil = VkStruct<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);

        VkPipelineColorBlendAttachmentState attachment = {};
        attachment.blendEnable = rs.srcBlend != BlendMode::None && rs.dstBlend != BlendMode::None;
        attachment.srcColorBlendFactor = BlendModeToVk(rs.srcBlend);
        attachment.dstColorBlendFactor = BlendModeToVk(rs.dstBlend);
        attachment.srcAlphaBlendFactor = attachment.srcColorBlendFactor;
        attachment.dstAlphaBlendFactor = attachment.dstColorBlendFactor;
        attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        const bool hasColour = colourFormat != VK_FORMAT_UNDEFINED;
        auto blend = VkStruct<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);
        blend.attachmentCount = hasColour ? 1 : 0;
        blend.pAttachments = &attachment;

        constexpr VkDynamicState dynamicStates[] = {
            VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE,
            VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP
        };
        auto dynamic = VkStruct<VkPipelineDynamicStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);
        dynamic.dynamicStateCount = static_cast<uint32_t>(std::size(dynamicStates));
        dynamic.pDynamicStates = dynamicStates;

        auto rendering = VkStruct<VkPipelineRenderingCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO);
        rendering.colorAttachmentCount = hasColour ? 1 : 0;
        rendering.pColorAttachmentFormats = &colourFormat;
        rendering.depthAttachmentFormat = depthFormat;

        auto info = VkStruct<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);
        info.pNext = &rendering;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &vertexInput;
        info.pInputAssemblyState = &inputAssembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &rasterization;
        info.pMultisampleState = &multisample;
        info.pDepthStencilState = &depthStencil;
        info.pColorBlendState = &blend;
        info.pDynamicState = &dynamic;
        info.layout = GetLayout(material).pipelineLayout;

        VkPipeline pipeline = VK_NULL_HANDLE;
        VK_CHECK(vkCreateGraphicsPipelines(VulkanContext::Get().GetDevice(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
        m_Pipelines[key] = pipeline;
        return pipeline;
    }
}

#endif
