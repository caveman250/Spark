#include "TextureSampleNode.h"
#include "NameGenerator.h"
#include "engine/asset/shader/ast/ShaderCompileContext.h"

namespace se::asset::shader::ast
{
    TextureSampleNode::TextureSampleNode(const std::string& samplerName,
                                         const std::string& uvVarName,
                                         int arrayIndex,
                                         const std::string& arrayIndexVar,
                                         const std::string& compareVarName,
                                         const bool cubeCompare)
        : m_SamplerName(samplerName)
        , m_UVVariableName(uvVarName)
        , m_ArrayIndex(arrayIndex)
        , m_ArrayIndexVar(arrayIndexVar)
        , m_CompareVariableName(compareVarName)
        , m_CubeCompare(cubeCompare)
    {
    }

    std::string TextureSampleNode::GetDebugString() const
    {
        return "TextureSampleNode";
    }

    void TextureSampleNode::ToGlsl(ShaderCompileContext&, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        std::string indexSuffix;
        if (m_ArrayIndex != -1)
        {
            indexSuffix = std::format("[{}]", m_ArrayIndex);
        }
        else if (!m_ArrayIndexVar.empty())
        {
            indexSuffix = std::format("[{}]", m_ArrayIndexVar);
        }

        if (!m_CompareVariableName.empty())
        {
            if (m_CubeCompare)
            {
                outShader += string::ArenaFormat("texture({}{}, vec4({}, {}))", alloc, m_SamplerName, indexSuffix, m_UVVariableName, m_CompareVariableName);
                return;
            }
            outShader += string::ArenaFormat("texture({}{}, vec3({}, {}))", alloc, m_SamplerName, indexSuffix, m_UVVariableName, m_CompareVariableName);
            return;
        }

        outShader += string::ArenaFormat("texture({}{}, {})", alloc, m_SamplerName, indexSuffix, m_UVVariableName);
    }

    void TextureSampleNode::ToMtlPreDeclarations(ShaderCompileContext&, string::ArenaString& outShader)
    {
        auto alloc = outShader.get_allocator();
        m_TempSamplerName = NameGenerator::GetName();
        if (!m_CompareVariableName.empty())
        {
            outShader += string::ArenaFormat("constexpr sampler {} __attribute__((unused))( address::clamp_to_edge, filter::linear, compare_func::less_equal );\n", alloc, m_TempSamplerName);
        }
        else
        {
            outShader += string::ArenaFormat("constexpr sampler {} __attribute__((unused))( address::repeat, filter::linear, max_anisotropy(4) );\n", alloc, m_TempSamplerName);
        }
    }

    void TextureSampleNode::ToMtl(ShaderCompileContext& context, string::ArenaString& outShader) const
    {
        auto alloc = outShader.get_allocator();
        const bool isInput = context.currentShader->FindInput(m_UVVariableName) != nullptr;
        std::string varName = isInput ? std::format("in.{}", m_UVVariableName)
                                      : m_UVVariableName;

        std::string indexSuffix;
        if (m_ArrayIndex != -1)
        {
            indexSuffix = std::format("[{}]", m_ArrayIndex);
        }
        else if (!m_ArrayIndexVar.empty())
        {
            auto it = context.tempRenames.find(m_ArrayIndexVar);
            const std::string& resolved = (it != context.tempRenames.end()) ? it->second : m_ArrayIndexVar;
            indexSuffix = std::format("[{}]", resolved);
        }

        if (!m_CompareVariableName.empty())
        {
            const bool compareIsInput = context.currentShader->FindInput(m_CompareVariableName) != nullptr;
            const std::string compareName = compareIsInput ? std::format("in.{}", m_CompareVariableName) : m_CompareVariableName;
            outShader += string::ArenaFormat("{}{}.sample_compare({}, {}, {})", alloc, m_SamplerName, indexSuffix, m_TempSamplerName, varName, compareName);
            return;
        }

        outShader += string::ArenaFormat("{}{}.sample({}, {})", alloc, m_SamplerName, indexSuffix, m_TempSamplerName, varName);
    }

    void TextureSampleNode::ApplyNameRemapping(const std::map<std::string, std::string>& newNames)
    {
        ASTNode::ApplyNameRemapping(newNames);
        if (newNames.contains(m_SamplerName))
        {
            m_SamplerName = newNames.at(m_SamplerName);
        }

        if (newNames.contains(m_UVVariableName))
        {
            m_UVVariableName = newNames.at(m_UVVariableName);
        }

        if (!m_ArrayIndexVar.empty() && newNames.contains(m_ArrayIndexVar))
        {
            m_ArrayIndexVar = newNames.at(m_ArrayIndexVar);
        }

        if (!m_CompareVariableName.empty() && newNames.contains(m_CompareVariableName))
        {
            m_CompareVariableName = newNames.at(m_CompareVariableName);
        }
    }
}