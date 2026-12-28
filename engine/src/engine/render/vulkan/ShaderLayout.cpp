#include "ShaderLayout.h"

#if VULKAN_RENDERER

#include "VulkanContext.h"
#include "engine/asset/shader/ast/TypeUtil.h"

namespace se::render::vulkan
{
    static uint32_t AlignUp(const uint32_t value, const uint32_t alignment)
    {
        return (value + alignment - 1) / alignment * alignment;
    }

    BlockLayout BuildBlockLayout(const UniformMap& uniforms, const bool shared)
    {
        using asset::shader::ast::AstType;
        BlockLayout ret;
        for (const auto& [name, uniform] : uniforms)
        {
            if (uniform.shared != shared || asset::shader::ast::TypeUtil::IsSamplerType(uniform.var.type))
            {
                continue;
            }

            uint32_t size = 4;
            uint32_t alignment = 4;
            switch (uniform.var.type)
            {
                case AstType::Int:
                case AstType::Float:
                case AstType::Bool:
                    break;
                case AstType::Vec2:
                case AstType::IVec2:
                    size = 8;
                    alignment = 8;
                    break;
                case AstType::Vec3:
                case AstType::IVec3:
                    size = 12;
                    alignment = 16;
                    break;
                case AstType::Vec4:
                case AstType::IVec4:
                    size = 16;
                    alignment = 16;
                    break;
                case AstType::Mat3:
                    size = 48;
                    alignment = 16;
                    break;
                case AstType::Mat4:
                    size = 64;
                    alignment = 16;
                    break;
                default:
                    SPARK_ASSERT(false, "Unhandled uniform type in block.");
                    continue;
            }

            UniformMember member;
            member.type = uniform.var.type;
            const bool isArray = uniform.var.arraySizeConstant > 0;
            if (isArray)
            {
                member.count = static_cast<uint32_t>(uniform.var.arraySizeConstant);
                alignment = 16;
                size = AlignUp(size, 16);
            }
            member.arrayStride = size;
            member.offset = AlignUp(ret.size, alignment);
            ret.size = member.offset + size * member.count;
            ret.members[name] = member;
        }
        return ret;
    }

    std::map<std::string, SamplerBinding> BuildSamplerBindings(const UniformMap& uniforms, const bool shared)
    {
        using asset::shader::ast::AstType;
        std::map<std::string, SamplerBinding> ret;
        uint32_t binding = shared ? FirstSharedSamplerBinding : FirstInstanceSamplerBinding;
        for (const auto& [name, uniform] : uniforms)
        {
            if (uniform.shared != shared || !asset::shader::ast::TypeUtil::IsSamplerType(uniform.var.type))
            {
                continue;
            }

            SamplerBinding sampler;
            sampler.binding = binding++;
            sampler.count = static_cast<uint32_t>(std::max(uniform.var.arraySizeConstant, 1));
            sampler.depth = uniform.var.type == AstType::Sampler2DDepth || uniform.var.type == AstType::SamplerCubeDepth;
            sampler.cube = uniform.var.type == AstType::SamplerCubeDepth;
            ret[name] = sampler;
        }
        return ret;
    }

    ProgramLayout BuildProgramLayout(const UniformMap& vertexUniforms, const UniformMap& fragmentUniforms)
    {
        ProgramLayout ret;
        ret.vertexBlock = BuildBlockLayout(vertexUniforms, false);
        ret.fragmentBlock = BuildBlockLayout(fragmentUniforms, false);
        ret.sharedBlock = BuildBlockLayout(fragmentUniforms, true);
        ret.samplers = BuildSamplerBindings(fragmentUniforms, false);
        ret.sharedSamplers = BuildSamplerBindings(fragmentUniforms, true);

        auto& context = VulkanContext::Get();
        std::vector<DescriptorBinding> instance;
        if (ret.vertexBlock.size > 0)
        {
            instance.push_back({ VertexBlockBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT });
        }
        if (ret.fragmentBlock.size > 0)
        {
            instance.push_back({ FragmentBlockBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT });
        }
        for (const auto& sampler : ret.samplers | std::views::values)
        {
            instance.push_back({ sampler.binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sampler.count, VK_SHADER_STAGE_FRAGMENT_BIT });
        }
        ret.instanceSetLayout = context.GetDescriptorSetLayout(instance);

        std::vector<DescriptorBinding> shared;
        if (ret.sharedBlock.size > 0)
        {
            shared.push_back({ SharedBlockBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT });
        }
        for (const auto& sampler : ret.sharedSamplers | std::views::values)
        {
            shared.push_back({ sampler.binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sampler.count, VK_SHADER_STAGE_FRAGMENT_BIT });
        }

        std::vector<VkDescriptorSetLayout> sets = { ret.instanceSetLayout };
        if (!shared.empty())
        {
            ret.sharedSetLayout = context.GetDescriptorSetLayout(shared);
            sets.push_back(ret.sharedSetLayout);
        }
        ret.pipelineLayout = context.GetPipelineLayout(sets);
        return ret;
    }
}

#endif
