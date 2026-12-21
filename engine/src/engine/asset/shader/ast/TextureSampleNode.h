#pragma once

#include "ASTNode.h"
#include "spark.h"

namespace se::asset::shader::ast
{
    class TextureSampleNode : public ASTNode
    {
        SPARK_CLASS()
    public:
        TextureSampleNode() {}
        TextureSampleNode(const std::string& textureName,
                   const std::string& uvName,
                   int arrayIndex = -1,
                   const std::string& arrayIndexVar = "",
                   const std::string& compareVarName = "",
                   bool cubeCompare = false);
        std::string GetDebugString() const override;
        void ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
        void ToMtlPreDeclarations(ShaderCompileContext& context, string::ArenaString& outShader) override;
        void ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
        void ApplyNameRemapping(const std::map<std::string, std::string> &newNames) override;
    private:
        SPARK_MEMBER(Serialized)
        std::string m_SamplerName = {};

        SPARK_MEMBER(Serialized)
        std::string m_UVVariableName = {};

        // only used during shader generation
        std::string m_TempSamplerName = {};

        SPARK_MEMBER(Serialized)
        int m_ArrayIndex = -1;

        SPARK_MEMBER(Serialized)
        std::string m_ArrayIndexVar;

        SPARK_MEMBER(Serialized)
        std::string m_CompareVariableName = {};

        SPARK_MEMBER(Serialized)
        bool m_CubeCompare = false;
    };
}
