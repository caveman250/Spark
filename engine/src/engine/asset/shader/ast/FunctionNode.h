#pragma once
#include "ASTNode.h"
#include "Types.h"
#include "Variable.h"

namespace se::asset::shader::ast
{
    struct FunctionParam : reflect::ObjectBase
    {
        SPARK_CLASS()

        FunctionParam() = default;
        FunctionParam(std::string name, Variable var)
            : name(std::move(name)), var(var)
        {}

        SPARK_MEMBER(Serialized)
        std::string name;

        SPARK_MEMBER(Serialized)
        Variable var;
    };

    class FunctionNode : public ASTNode
    {
    public:
        SPARK_CLASS()

        FunctionNode() = default;
        FunctionNode(std::string name, AstType returnType, std::vector<FunctionParam> params)
            : m_Name(std::move(name)), m_ReturnType(returnType), m_Params(std::move(params)) {}

        std::string GetDebugString() const override;
        void ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
        void ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const override;

        const std::string& GetName() const { return m_Name; }
        AstType GetReturnType() const { return m_ReturnType; }
        const std::vector<FunctionParam>& GetParams() const { return m_Params; }

    private:
        SPARK_MEMBER(Serialized)
        std::string m_Name;

        SPARK_MEMBER(Serialized)
        AstType m_ReturnType = AstType::Void;

        SPARK_MEMBER(Serialized)
        std::vector<FunctionParam> m_Params;
    };

    class ReturnNode : public ASTNode
    {
    public:
        SPARK_CLASS()

        std::string GetDebugString() const override;
        void ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
        void ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
    };

    class FunctionCallNode : public ASTNode
    {
    public:
        SPARK_CLASS()

        FunctionCallNode() = default;
        explicit FunctionCallNode(std::string name) : m_Name(std::move(name)) {}

        std::string GetDebugString() const override;
        void ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const override;
        void ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const override;

        const std::string& GetName() const { return m_Name; }

    private:
        SPARK_MEMBER(Serialized)
        std::string m_Name;
    };
}