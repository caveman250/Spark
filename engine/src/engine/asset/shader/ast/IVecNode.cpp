#include "IVecNode.h"

#include "engine/memory/ArenaAllocator.h"

namespace se::asset::shader::ast
{
    std::string IVecNode::GetDebugString() const
    {
        return std::format("IVecNode - {}", m_Size);
    }

    void IVecNode::ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        outShader.append(string::ArenaFormat("ivec{}(", alloc, m_Size));
        for (size_t i = 0; i < m_Children.size(); ++i)
        {
            m_Children[i]->ToGlsl(context, outShader);
            if (i < m_Children.size() - 1 && outShader.back() != '-')
            {
                outShader.append(",");
            }
        }
        outShader.append(")");
    }

    void IVecNode::ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        outShader.append(string::ArenaFormat("int{}(", alloc, m_Size));
        for (size_t i = 0; i < m_Children.size(); ++i)
        {
            m_Children[i]->ToMtl(context, outShader);
            if (i < m_Children.size() - 1 && outShader.back() != '-')
            {
                outShader.append(",");
            }
        }
        outShader.append(")");
    }
}
