#pragma once
#include "ASTNode.h"

namespace se::asset::shader::ast
{
    class IVecNode : public ASTNode
    {
        SPARK_CLASS()

    public:
        IVecNode() = default;
        explicit IVecNode(int size) : m_Size(size) {}

        std::string GetDebugString() const override;
        void ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
        void ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
    private:
        SPARK_MEMBER(Serialized)
        int m_Size = 4;
    };
}
