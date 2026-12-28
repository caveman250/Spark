#include "ShaderCompiler.h"

#include "Lexer.h"
#include "Parser.h"
#include "ShaderCombiner.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/ShaderSettings.h"
#include "engine/asset/shader/ast/ASTNode.h"
#include "engine/asset/shader/ast/OutputNode.h"
#include "engine/asset/shader/ast/ShaderCompileContext.h"
#include "engine/asset/shader/ast/TypeUtil.h"
#include "engine/memory/Arena.h"
#include "engine/render/Renderer.h"
#include "engine/render/vulkan/ShaderLayout.h"

namespace se::asset::shader
{
    static std::optional<Shader> Parse(compiler::Lexer lexer, std::string& outError)
    {
        try
        {
            compiler::Parser parser(std::move(lexer));
            auto result = parser.Parse();
            if (const auto* parseError = std::get_if<compiler::ParseError>(&result))
            {
                outError = parseError->line == 0
                    ? parseError->error
                    : std::format("line:{} pos:{}: {}", parseError->line, parseError->pos, parseError->error);
                return std::nullopt;
            }
            return std::get<Shader>(result);
        }
        catch (const std::exception& exception)
        {
            outError = std::format("Invalid number: {}", exception.what());
            return std::nullopt;
        }
    }

    std::optional<Shader> ShaderCompiler::CompileShader(const std::string& filePath)
    {
        debug::Log::Info("Compiling shader: {0}", filePath.c_str());
        std::string error;
        auto shader = Parse(compiler::Lexer(filePath), error);
        if (!shader)
        {
            debug::Log::Error("Shader Compile Error - {0} - {1}", filePath, error);
            return std::nullopt;
        }
        debug::Log::Info("Success");
        return shader;
    }

#if SPARK_EDITOR
    std::optional<Shader> ShaderCompiler::CompileShaderSource(const std::string& source, std::string& outError)
    {
        return Parse(compiler::Lexer::FromSource(source), outError);
    }
#endif

    std::vector<std::pair<std::string, ast::Variable>> ShaderCompiler::GatherUsedUniforms(const std::vector<std::shared_ptr<Shader>>& shaderAssets)
    {
        std::vector<std::pair<std::string, ast::Variable>> ret;

        for (const auto& shader : shaderAssets)
        {
            const auto& uniforms = shader->GetUniformVariables();
            for (const auto& uniform : uniforms)
            {
                ret.emplace_back(uniform.first, uniform.second.var);
            }
        }

        return ret;
    }

    std::optional<std::string> ShaderCompiler::GeneratePlatformShader(
        const std::vector<std::shared_ptr<Shader>> &shaderAssets, const ShaderSettings &settings,
        const render::VertexBuffer &vb, ast::ShaderCompileContext& context)
    {
        std::optional<Shader> newShader = std::nullopt;
        std::vector<Shader> additionalStages;
        for (auto& shader : shaderAssets)
        {
            if (!newShader.has_value())
            {
                newShader = Shader(*shader.get());
            }
            else
            {
                additionalStages.emplace_back(Shader(*shader.get()));
            }
        }

        SPARK_ASSERT(newShader.has_value());

        auto combiner = compiler::ShaderCombiner(vb);
        for (auto additionalStage : additionalStages)
        {
            newShader = combiner.Combine(newShader.value(), additionalStage);
        }

        context.currentShader = &newShader.value();
        combiner.ResolveCombinedShaderPorts(newShader.value(), context);

        if (!ResolveSettings(newShader.value(), settings))
        {
            return std::nullopt;
        }
        
        if (context.currentShader->GetType() == ShaderType::Vertex)
        {
            context.vertShader = std::make_shared<Shader>(*context.currentShader);
        }
        else if (context.currentShader->GetType() == ShaderType::Fragment)
        {
            context.fragShader = std::make_shared<Shader>(*context.currentShader);
        }

        const auto renderApiType = render::Renderer::Get<render::Renderer>()->GetRenderAPIType();
        if (renderApiType == render::RenderAPI::OpenGL)
        {
            return AstToGlsl(newShader.value(), context);
        }
        else if (renderApiType == render::RenderAPI::Metal)
        {
            return AstToMtl(newShader.value(), context);
        }
#if VULKAN_RENDERER
        else if (renderApiType == render::RenderAPI::Vulkan)
        {
            return AstToVulkanGlsl(newShader.value(), context);
        }
#endif
        else
        {
            SPARK_ASSERT(false, "ShaderCompiler::GeneratePlatformShader - Unhandled RenderAPI");
            return "";
        }
    }

    bool ShaderCompiler::ResolveSettings(Shader& shader, const ShaderSettings& settings)
    {
        for (const auto& name: shader.GetSettingVariables() | std::views::keys)
        {
            if (!SPARK_VERIFY(settings.HasDefinition(name)))
            {
                return false;
            }

            auto replacementText = settings.GetSettingText(name);
            for (const auto& node : shader.GetNodes())
            {
                auto value = settings.GetSettingValue(name);
                std::visit([&shader, node, name](auto&& arg)
                {
                    using T = std::decay_t<decltype(arg)>;
                    if constexpr (std::is_same_v<T, int>)
                        ReplaceSettingReferenceWithConstant(shader, node.get(), name, arg);
                    else if constexpr (std::is_same_v<T, float>)
                        ReplaceSettingReferenceWithConstant(shader, node.get(), name, arg);
                    else if constexpr (std::is_same_v<T, math::Vec2>)
                        ReplaceSettingReferenceWithConstant(shader, node.get(), name, arg);
                    else if constexpr (std::is_same_v<T, math::Vec3>)
                        ReplaceSettingReferenceWithConstant(shader, node.get(), name, arg);
                    else if constexpr (std::is_same_v<T, math::Vec4>)
                        ReplaceSettingReferenceWithConstant(shader, node.get(), name, arg);
                    else
                        SPARK_ASSERT(false, "Unhandled Shader Setting Value type!");
                }, value);
            }

            for (auto& var: shader.m_Uniforms | std::views::values)
            {
                if (var.var.arraySizeVariable == name)
                {
                    var.var.arraySizeConstant = std::stoi(replacementText);
                    var.var.arraySizeVariable = {};
                }
            }

            for (auto& var: shader.m_GlobalVariables | std::views::values)
            {
                if (var.arraySizeVariable == name)
                {
                    var.arraySizeConstant = std::stoi(replacementText);
                    var.arraySizeVariable = {};
                }
            }

            for (const auto& input: shader.m_Inputs | std::views::values)
            {
                if (input->GetVar().arraySizeVariable == name)
                {
                    input->SetVar(ast::Variable(input->GetVar().type, std::stoi(replacementText)));
                }
            }

            for (const auto& output: shader.m_Outputs | std::views::values)
            {
                if (output->GetVar().arraySizeVariable == name)
                {
                    output->SetVar(ast::Variable(output->GetVar().type, std::stoi(replacementText)));
                }
            }
        }

        return true;
    }

    std::string ShaderCompiler::AstToGlsl(const Shader &ast, ast::ShaderCompileContext& context)
    {
#if 0
        for (const auto *node: ast.GetNodes())
        {
            node->DebugPrint(0);
        }
#endif

        memory::Arena arena;
        const memory::ArenaAllocator<char> alloc(arena);
        string::ArenaString shader(alloc);

        shader.append("#version 410\n");


        for (const auto& node: ast.GetInputs() | std::views::values)
        {
            node->ToGlsl(context, shader);
        }

        for (const auto& node: ast.GetOutputs() | std::views::values)
        {
            node->ToGlsl(context, shader);
        }

        const auto declare = [](const std::string& name, const SerializedVariable& var)
        {
            std::string arrayText = "";
            if (!var.var.arraySizeVariable.empty())
            {
                arrayText = std::format("[{}]", var.var.arraySizeVariable);
            }
            else if (var.var.arraySizeConstant != 0)
            {
                arrayText = std::format("[{}]", var.var.arraySizeConstant);
            }

            return std::format("{0} {1}{2};\n", ast::TypeUtil::TypeToGlsl(var.var.type), name, arrayText);
        };

        std::string sharedBlock;
        for (const auto& [name, var] : ast.GetUniformVariables())
        {
            if (var.shared && !ast::TypeUtil::IsSamplerType(var.var.type))
            {
                sharedBlock += declare(name, var);
                continue;
            }

            shader.append("uniform ");
            shader.append(declare(name, var));
        }

        if (!sharedBlock.empty())
        {
            shader.append("layout(std140) uniform SharedData\n{\n");
            shader.append(sharedBlock);
            shader.append("};\n");
        }

        for (const auto& node: ast.GetNodes())
        {
            node->ToGlsl(context, shader);
        }

        return shader.c_str();
    }

#if VULKAN_RENDERER
    std::string ShaderCompiler::AstToVulkanGlsl(const Shader& ast, ast::ShaderCompileContext& context)
    {
        namespace vulkan = render::vulkan;

        memory::Arena arena;
        const memory::ArenaAllocator<char> alloc(arena);
        string::ArenaString shader(alloc);

        shader.append("#version 450\n");

        const auto locationCount = [](const ast::Variable& var)
        {
            const int columns = var.type == ast::AstType::Mat4 ? 4 : var.type == ast::AstType::Mat3 ? 3 : 1;
            return columns * std::max(var.arraySizeConstant, 1);
        };
        const auto appendLocation = [&shader](const int location)
        {
            shader.append(std::format("layout(location = {}) ", location).c_str());
        };

        const bool isVertex = ast.GetType() == ShaderType::Vertex;
        if (isVertex)
        {
            for (const auto& node : ast.GetInputs() | std::views::values)
            {
                node->ToGlsl(context, shader);
            }
        }
        else
        {
            // has to match the location the vertex shader writes the output of the same name to.
            std::map<std::string, int> locations;
            int location = 0;
            for (const auto& [name, node] : context.vertShader->GetOutputs())
            {
                locations[name] = location;
                location += locationCount(node->GetVar());
            }

            for (const auto& [name, node] : ast.GetInputs())
            {
                const auto it = locations.find(name);
                appendLocation(it != locations.end() ? it->second : location++);
                node->ToGlsl(context, shader);
            }
        }

        int location = 0;
        for (const auto& node : ast.GetOutputs() | std::views::values)
        {
            appendLocation(location);
            location += locationCount(node->GetVar());
            node->ToGlsl(context, shader);
        }

        const auto appendBlock = [&shader, &ast](const vulkan::BlockLayout& layout, const uint32_t set,
                                                 const uint32_t binding, const char* name)
        {
            if (layout.members.empty())
            {
                return;
            }

            // members have to be declared in offset order, which is the order they were laid out in.
            std::string block = std::format("layout(set = {}, binding = {}, std140) uniform {}\n{{\n", set, binding, name);
            for (const auto& [memberName, variable] : ast.GetUniformVariables())
            {
                const auto member = layout.members.find(memberName);
                if (member == layout.members.end())
                {
                    continue;
                }
                const std::string arrayText = variable.var.arraySizeConstant > 0
                    ? std::format("[{}]", variable.var.arraySizeConstant) : "";
                block += std::format("layout(offset = {}) {} {}{};\n", member->second.offset,
                                     ast::TypeUtil::TypeToGlsl(variable.var.type), memberName, arrayText);
            }
            block += "};\n";
            shader.append(block.c_str());
        };

        const auto appendSamplers = [&shader, &ast](const bool shared, const uint32_t set)
        {
            for (const auto& [name, sampler] : vulkan::BuildSamplerBindings(ast.GetUniformVariables(), shared))
            {
                const auto& var = ast.GetUniformVariables().at(name).var;
                const std::string arrayText = var.arraySizeConstant > 0 ? std::format("[{}]", var.arraySizeConstant) : "";
                shader.append(std::format("layout(set = {}, binding = {}) uniform {} {}{};\n", set, sampler.binding,
                                          ast::TypeUtil::TypeToGlsl(var.type), name, arrayText).c_str());
            }
        };

        appendBlock(vulkan::BuildBlockLayout(ast.GetUniformVariables(), false), vulkan::InstanceSet,
                    isVertex ? vulkan::VertexBlockBinding : vulkan::FragmentBlockBinding, "InstanceData");
        if (isVertex)
        {
            for (const auto& uniform : ast.GetUniformVariables() | std::views::values)
            {
                SPARK_ASSERT(!uniform.shared && !ast::TypeUtil::IsSamplerType(uniform.var.type),
                             "Shared uniforms and textures aren't supported in vertex shaders.");
            }
        }
        else
        {
            appendBlock(vulkan::BuildBlockLayout(ast.GetUniformVariables(), true), vulkan::SharedSet,
                        vulkan::SharedBlockBinding, "SharedData");
            appendSamplers(false, vulkan::InstanceSet);
            appendSamplers(true, vulkan::SharedSet);
        }

        for (const auto& node: ast.GetNodes())
        {
            node->ToGlsl(context, shader);
        }

        return shader.c_str();
    }
#endif

    std::string ShaderCompiler::AstToMtl(const Shader& ast, ast::ShaderCompileContext& context)
    {
#if 0
        for (const auto *node: ast.GetNodes())
        {
            node->DebugPrint(0);
        }
#endif

        memory::Arena arena;
        memory::ArenaAllocator<char> alloc(arena);
        string::ArenaString shader(alloc);

        shader.append("#include <metal_stdlib>\nusing namespace metal;\n");

        shader.append(string::ArenaFormat("struct v2f\n{{\nfloat4 {0} [[position]];\n", alloc, context.vertexPositionOutputName));
        if (ast.GetType() == ShaderType::Vertex)
        {
            for (const auto& node: ast.GetOutputs() | std::views::values)
            {
                node->ToMtl(context, shader);
            }
        }
        else if (ast.GetType() == ShaderType::Fragment)
        {
            for (const auto& node: ast.GetInputs() | std::views::values)
            {
                node->ToMtl(context, shader);
            }
        }
        shader.append("};\n");

        if (ast.GetType() == ShaderType::Fragment)
        {
            shader.append("struct FragmentOutput\n{\n");
            int i = 0;
            for (const auto& [name, node] : ast.GetOutputs())
            {
                shader += string::ArenaFormat("{} {} [[color({})]];\n", alloc, ast::TypeUtil::TypeToMtl(node->GetVar().type), name, i++);
            }
            shader.append("};\n");
        }

        const auto appendStruct = [&ast, &shader](const char* structName, const bool shared)
        {
            std::string members;
            for (const auto& [name, var] : ast.GetUniformVariables())
            {
                // Metal defines samplers as fragment shader main args.
                if (var.shared != shared || ast::TypeUtil::IsSamplerType(var.var.type))
                {
                    continue;
                }
                std::string arrayText = "";
                if (!var.var.arraySizeVariable.empty())
                {
                    arrayText = std::format("[{}]", var.var.arraySizeVariable);
                }
                else if (var.var.arraySizeConstant != 0)
                {
                    arrayText = std::format("[{}]", var.var.arraySizeConstant);
                }

                members += std::format("{0} {1}{2};\n", ast::TypeUtil::TypeToMtl(var.var.type), name, arrayText);
            }

            if (shared && members.empty())
            {
                return;
            }

            shader.append("struct ");
            shader.append(structName);
            shader.append("\n{\n");
            shader.append(members);
            shader.append("};\n");
        };

        appendStruct("UniformData", false);
        appendStruct("SharedData", true);

        for (const auto& node: ast.GetNodes())
        {
            node->ToMtl(context, shader);
        }

        return shader.c_str();
    }
}
