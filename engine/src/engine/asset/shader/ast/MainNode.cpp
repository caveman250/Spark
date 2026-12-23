#include "MainNode.h"

#include "InputNode.h"
#include "OutputNode.h"
#include "ShaderCompileContext.h"
#include "SharedBindings.h"
#include "TypeUtil.h"
#include "engine/asset/shader/Shader.h"

namespace se::asset::shader::ast
{
    std::string MainNode::GetDebugString() const
    {
        return "MainNode";
    }

    void MainNode::ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        outShader.append("void main()\n{\n");
        for (const auto& child : m_Children)
        {
           child->ToGlsl(context, outShader);
        }
        outShader.append("}\n");
    }

    void MainNode::ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();

        if (context.currentShader->GetType() == ShaderType::Vertex)
        {
            outShader.append("v2f vertex vertexMain(uint vertexId [[vertex_id]]");
            for (const auto& val: context.currentShader->GetInputs() | std::views::values)
            {
                outShader.append(",\n");
                val->ToMtl(context, outShader);
            }
            if (! context.currentShader->GetUniformVariables().empty())
            {
                outShader += string::ArenaFormat(",\ndevice const UniformData& inUniforms [[buffer({})]]", alloc, context.vertShader->GetInputs().size());
            }
            outShader.append(")\n{\n v2f out;\n");
        }
        else
        {
            outShader.append("FragmentOutput fragment fragmentMain(v2f in [[stage_in]]");
            int index = 0;
            int sharedIndex = SharedTextureSlotOffset;
            bool hasSharedData = false;
            for (const auto& [name, uniform] : context.currentShader->GetUniformVariables())
            {
                if (uniform.var.type == AstType::Sampler2D
                    || uniform.var.type == AstType::Sampler2DDepth
                    || uniform.var.type == AstType::SamplerCubeDepth)
                {
                    int arraySize = uniform.var.arraySizeConstant;
                    if (!uniform.var.arraySizeVariable.empty())
                    {
                        SPARK_ASSERT(false, "TODO");
                        // if (auto setting = context.currentShader->FindSetting(uniform.var.arraySizeVariable))
                        // {
                        //     arraySize = setting->intValue; // adjust to match your setting value accessor
                        // }
                    }

                    int& slot = uniform.shared ? sharedIndex : index;
                    const char* texType = "texture2d";
                    if (uniform.var.type == AstType::Sampler2DDepth)
                    {
                        texType = "depth2d";
                    }
                    else if (uniform.var.type == AstType::SamplerCubeDepth)
                    {
                        texType = "depthcube";
                    }
                    if (arraySize > 0)
                    {
                        outShader += string::ArenaFormat(",\narray<{}<float, access::sample>, {}> {} [[texture({})]]", alloc, texType, arraySize, name, slot);
                        slot += arraySize;
                    }
                    else
                    {
                        outShader += string::ArenaFormat(",\n{}<float, access::sample> {} [[texture({})]]", alloc, texType, name, slot++);
                    }
                }
                else if (uniform.shared)
                {
                    hasSharedData = true;
                }
            }
            if (!context.currentShader->GetUniformVariables().empty())
            {
                outShader += ",\nconstant UniformData& inUniforms [[buffer(0)]]";
            }
            if (hasSharedData)
            {
                outShader += string::ArenaFormat(",\nconstant SharedData& inShared [[buffer({})]]", alloc, SharedUniformBinding);
            }
            outShader.append(")\n{\nFragmentOutput out;\n");
        }

        for (const auto& node: context.currentShader->GetNodes())
        {
            node->ToMtlPreDeclarations(context, outShader);
        }

        for (const auto& child : m_Children)
        {
            child->ToMtl(context, outShader);
        }

        outShader.append("return out;\n");

        outShader.append("}\n");
    }
}
