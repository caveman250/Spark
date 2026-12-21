#include "FunctionNode.h"
#include "ShaderCompileContext.h"
#include "TypeUtil.h"

namespace se::asset::shader::ast
{
    std::string FunctionNode::GetDebugString() const
    {
        return std::format("FunctionNode({})", m_Name);
    }

    void FunctionNode::ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        outShader += string::ArenaFormat("{} {}(", alloc, TypeUtil::TypeToGlsl(m_ReturnType), m_Name);
        for (size_t i = 0; i < m_Params.size(); ++i)
        {
            if (i > 0) outShader.append(", ");
            outShader += string::ArenaFormat("{} {}", alloc, TypeUtil::TypeToGlsl(m_Params[i].var.type), m_Params[i].name);
        }
        outShader.append(")\n{\n");
        for (const auto& child : m_Children)
        {
            child->ToGlsl(context, outShader);
        }
        outShader.append("}\n");
    }

    void FunctionNode::ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        // Reuse your TypeUtil::TypeToMtl helper if you have one, otherwise adjust type names here
        outShader += string::ArenaFormat("{} {}(", alloc, TypeUtil::TypeToMtl(m_ReturnType), m_Name);
        for (size_t i = 0; i < m_Params.size(); ++i)
        {
            if (i > 0) outShader.append(", ");
            outShader += string::ArenaFormat("{} {}", alloc, TypeUtil::TypeToMtl(m_Params[i].var.type), m_Params[i].name);
        }
        outShader.append(")\n{\n");
        for (const auto& child : m_Children)
        {
            child->ToMtl(context, outShader);
        }
        outShader.append("}\n");
    }

    std::string ReturnNode::GetDebugString() const
    {
        return "ReturnNode";
    }

    void ReturnNode::ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        outShader.append("return ");
        for (const auto& child : m_Children)
        {
            child->ToGlsl(context, outShader);
        }
        outShader.append(";\n");
    }

    void ReturnNode::ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        outShader.append("return ");
        for (const auto& child : m_Children)
        {
            child->ToMtl(context, outShader);
        }
        outShader.append(";\n");
    }

    std::string FunctionCallNode::GetDebugString() const
    {
        return std::format("FunctionCallNode({})", m_Name);
    }

    void FunctionCallNode::ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        outShader += string::ArenaFormat("{}(", alloc, m_Name);
        for (size_t i = 0; i < m_Children.size(); ++i)
        {
            if (i > 0) outShader.append(", ");
            m_Children[i]->ToGlsl(context, outShader);
        }
        outShader.append(")");
    }

    void FunctionCallNode::ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        outShader += string::ArenaFormat("{}(", alloc, m_Name);
        for (size_t i = 0; i < m_Children.size(); ++i)
        {
            if (i > 0) outShader.append(", ");
            m_Children[i]->ToMtl(context, outShader);
        }
        outShader.append(")");
    }
}