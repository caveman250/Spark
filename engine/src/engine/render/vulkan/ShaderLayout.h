#pragma once

#include "VK_fwd.h"

#if VULKAN_RENDERER

#include "engine/asset/shader/Shader.h"

namespace se::render::vulkan
{
    inline constexpr uint32_t InstanceSet = 0;
    inline constexpr uint32_t SharedSet = 1;
    inline constexpr uint32_t VertexBlockBinding = 0;
    inline constexpr uint32_t FragmentBlockBinding = 1;
    inline constexpr uint32_t FirstInstanceSamplerBinding = 2;
    inline constexpr uint32_t SharedBlockBinding = 0;
    inline constexpr uint32_t FirstSharedSamplerBinding = 1;

    struct UniformMember
    {
        asset::shader::ast::AstType type = {};
        uint32_t offset = 0;
        uint32_t arrayStride = 0;
        uint32_t count = 1;
    };

    // std140 layout of a uniform block. The generated shader declares these offsets, so the two always agree.
    struct BlockLayout
    {
        std::map<std::string, UniformMember> members;
        uint32_t size = 0;
    };

    struct SamplerBinding
    {
        uint32_t binding = 0;
        uint32_t count = 1;
        bool depth = false;
        bool cube = false;
    };

    using UniformMap = std::map<std::string, asset::SerializedVariable>;

    BlockLayout BuildBlockLayout(const UniformMap& uniforms, bool shared);
    std::map<std::string, SamplerBinding> BuildSamplerBindings(const UniformMap& uniforms, bool shared);

    struct ProgramLayout
    {
        BlockLayout vertexBlock;
        BlockLayout fragmentBlock;
        BlockLayout sharedBlock;
        std::map<std::string, SamplerBinding> samplers;
        std::map<std::string, SamplerBinding> sharedSamplers;
        VkDescriptorSetLayout instanceSetLayout = VK_NULL_HANDLE;
        VkDescriptorSetLayout sharedSetLayout = VK_NULL_HANDLE;
        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    };

    ProgramLayout BuildProgramLayout(const UniformMap& vertexUniforms, const UniformMap& fragmentUniforms);
}

#endif
