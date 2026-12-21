#include "BinaryExpressionNode.h"

namespace se::asset::shader::ast
{
    static bool IsAssignmentOperator(OperatorType opType)
    {
        return opType == OperatorType::Equals ||
               opType == OperatorType::AddEquals ||
               opType == OperatorType::SubtractEquals ||
               opType == OperatorType::MultiplyEquals ||
               opType == OperatorType::DivideEquals;
    }

    BinaryExpressionNode::BinaryExpressionNode(OperatorType opType)
        : m_OpType(opType)
    {

    }

    std::string BinaryExpressionNode::GetDebugString() const
    {
        return std::format("BinaryExpressionNode - {}, children {}", OperatorUtil::OperatorTypeToGlsl(m_OpType), m_Children.size());
    }

    void BinaryExpressionNode::ToGlsl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        SPARK_ASSERT(m_Children.size() == 2 || (m_Children.size() == 1 && m_OpType == OperatorType::Subtract), "Expected 1 or 2 children. Got {}", m_Children.size());

        const bool wrap = !IsAssignmentOperator(m_OpType);

        if (m_Children.size() == 1)
        {
            if (wrap) outShader.append("(");
            outShader.append(OperatorUtil::OperatorTypeToGlsl(m_OpType));
            m_Children[0]->ToGlsl(context, outShader);
            if (wrap) outShader.append(")");
        }
        else
        {
            if (wrap) outShader.append("(");
            m_Children[0]->ToGlsl(context, outShader);
            outShader.append(OperatorUtil::OperatorTypeToGlsl(m_OpType));
            m_Children[1]->ToGlsl(context, outShader);
            if (wrap) outShader.append(")");
        }
    }

    void BinaryExpressionNode::ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        SPARK_ASSERT(m_Children.size() == 2 || (m_Children.size() == 1 && m_OpType == OperatorType::Subtract), "Expected 1 or 2 children. Got {}", m_Children.size());

        const bool wrap = !IsAssignmentOperator(m_OpType);

        if (m_Children.size() == 1)
        {
            if (wrap) outShader.append("(");
            outShader.append(OperatorUtil::OperatorTypeToGlsl(m_OpType));
            m_Children[0]->ToMtl(context, outShader);
            if (wrap) outShader.append(")");
        }
        else
        {
            if (wrap) outShader.append("(");
            m_Children[0]->ToMtl(context, outShader);
            outShader.append(OperatorUtil::OperatorTypeToGlsl(m_OpType));
            m_Children[1]->ToMtl(context, outShader);
            if (wrap) outShader.append(")");
        }
    }
}