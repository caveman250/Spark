#include "OutputNode.h"

#include "ShaderCompileContext.h"
#include "TypeUtil.h"
#include "engine/asset/shader/Shader.h"

namespace se::asset::shader::ast
{
    OutputNode::OutputNode(const Variable& var, const std::string& name)
        : m_Var(var)
        , m_Name(name)
    {
    }

    std::string OutputNode::GetDebugString() const
    {
        return std::format("OutputNode - {}, {}", TypeUtil::TypeToGlsl(m_Var.type), m_Name);
    }

    void OutputNode::ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        std::string arrayTag = "";
        if (!m_Var.arraySizeVariable.empty())
        {
            arrayTag = std::format("[{}]", m_Var.arraySizeVariable);
        }
        else if (m_Var.arraySizeConstant != 0)
        {
            arrayTag = std::format("[{}]", m_Var.arraySizeConstant);
        }
        if (TypeUtil::IsIntegerType(m_Var.type) && context.currentShader->GetType() == ShaderType::Vertex)
        {
            outShader += "flat ";
        }
        outShader += string::ArenaFormat("out {} {}{};\n", alloc, TypeUtil::TypeToGlsl(m_Var.type), m_Name, arrayTag);
    }

    void OutputNode::ToMtl(ShaderCompileContext&, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        const char* interpolation = TypeUtil::IsIntegerType(m_Var.type) ? " [[flat]]" : "";
        if (!m_Var.arraySizeVariable.empty())
        {
            SPARK_ASSERT(false, "variables sized array not spported in shader outputs in mtl.");
        }

        if (m_Var.arraySizeConstant > 0)
        {
            for (int i = 0; i < m_Var.arraySizeConstant; ++i)
            {
                outShader += string::ArenaFormat("{} {}{}{};\n", alloc, TypeUtil::TypeToMtl(m_Var.type), m_Name, i, interpolation);
            }
        }
        else
        {
            outShader += string::ArenaFormat("{} {}{};\n", alloc, TypeUtil::TypeToMtl(m_Var.type), m_Name, interpolation);
        }
    }

    const Variable& OutputNode::GetVar() const
    {
        return m_Var;
    }

    const std::string& OutputNode::GetName() const
    {
        return m_Name;
    }
}
