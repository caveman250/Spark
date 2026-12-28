#include "ShaderCombiner.h"

#include "spark.h"
#include "engine/asset/shader/Shader.h"
#include "engine/asset/shader/ast/EndOfExpressionNode.h"
#include "engine/asset/shader/ast/InputAttributeNode.h"
#include "engine/asset/shader/ast/MainNode.h"
#include "engine/asset/shader/ast/NameGenerator.h"
#include "engine/asset/shader/ast/OutputNode.h"
#include "engine/asset/shader/ast/OutputPortNode.h"
#include "engine/asset/shader/ast/ShaderCompileContext.h"
#include "engine/asset/shader/ast/VariableDeclarationNode.h"
#include "engine/asset/shader/ast/VariableReferenceNode.h"
#include "engine/render/Renderer.h"
#include "engine/render/VertexBuffer.h"

namespace se::asset::shader::compiler
{
    std::map<std::string, std::string> RemapOutputsToOthersInputs(Shader &left, const Shader &right)
    {
        std::set<std::shared_ptr<ast::OutputPortNode>> outputPortsToRemove;
        std::map<std::string, std::string> ret;
        const auto main = left.FindMain();
        for (const auto &[name, port]: left.GetOutputPorts())
        {
            for (const auto& otherPort: right.GetInputPorts() | std::views::values)
            {
                if (port->GetPortName() == otherPort->GetPortName())
                {
                    auto newName = ast::NameGenerator::GetName();
                    ret[otherPort->GetPortName()] = newName;

                    // replace all writes in current shader with new name
                    std::map<std::string, std::string> renameMap = { {name.data(), newName} };
                    for (const auto& node: left.GetNodes())
                    {
                        node->ApplyNameRemapping(renameMap);
                    }

                    // insert local variable declaration for port being removed
                    main.second->m_Children.insert(main.second->m_Children.begin(), std::make_shared<ast::VariableDeclarationNode>(newName, port->GetVar(), false));
                    main.second->m_Children.insert(main.second->m_Children.begin() + 1, std::make_shared<ast::EndOfExpressionNode>());

                    // mark for removal
                    outputPortsToRemove.insert(port);

                    break;
                }
            }
        }

        for (const auto& port : outputPortsToRemove)
        {
            left.RemoveOutputPort(port->GetName());
        }

        return ret;
    }

    void FixDuplicateNames(const Shader &left, Shader &right)
    {
        std::map<std::string, std::string> nameMap;
        for (const auto& node: left.GetNodes())
        {
            node->CollectUsedNames(nameMap);
        }
        for (const auto& port: left.GetInputPorts() | std::views::values)
        {
            port->CollectUsedNames(nameMap);
        }
        for (const auto& port: left.GetOutputPorts() | std::views::values)
        {
            port->CollectUsedNames(nameMap);
        }
        for (auto& newName: nameMap | std::views::values)
        {
            newName = ast::NameGenerator::GetName();
        }
        for (const auto& node: right.GetNodes())
        {
            node->ApplyNameRemapping(nameMap);
        }
        for (const auto& port: right.GetInputPorts() | std::views::values)
        {
            port->ApplyNameRemapping(nameMap);
        }
        for (const auto& port: right.GetOutputPorts() | std::views::values)
        {
            port->ApplyNameRemapping(nameMap);
        }

        for (auto &scope: right.GetScopeStack())
        {
            for (const auto &[name, newName]: nameMap)
            {
                if (scope.m_Variables.contains(name))
                {
                    auto var = scope.m_Variables.at(name);
                    scope.m_Variables.erase(name);
                    scope.m_Variables.insert({newName, var});
                }
            }
        }

        for (const auto &[name, newName]: nameMap)
        {
            if (right.GetGlobalVariables().contains(name))
            {
                auto var = right.GetGlobalVariables().at(name);
                right.GetGlobalVariables().erase(name);
                right.GetGlobalVariables().insert({newName, var});
            }
        }
    }

    void ReplaceInputPortsWithPreviousStageLocalVars(Shader &left, const std::map<std::string, std::string> &nameMap)
    {
        std::set<std::shared_ptr<ast::InputPortNode>> inputPortsToRemove;
        for (const auto &[name, port]: left.GetInputPorts())
        {
            if (nameMap.contains(port->GetPortName()))
            {
                // replace all reads in current shader with new name
                std::map<std::string, std::string> renameMap = { { name.data(), nameMap.at(port->GetPortName()) } };
                for (const auto& node: left.GetNodes())
                {
                    node->ApplyNameRemapping(renameMap);
                }

                // mark for removal
                inputPortsToRemove.insert(port);
            }
        }

        for (const auto& port : inputPortsToRemove)
        {
            left.RemoveInputPort(port->GetName());
        }
    }

    void ConnectPorts(Shader &left, Shader &right)
    {
        const auto portRemap = RemapOutputsToOthersInputs(left, right);
        ReplaceInputPortsWithPreviousStageLocalVars(right, portRemap);
    }

    void CleanupDuplicatePorts(Shader& left, const Shader& right)
    {
        // inputs
        std::set<std::shared_ptr<ast::InputPortNode>> inputPortsToRemove;
        for (auto& [name, port] : left.GetInputPorts())
        {
            auto portName = port->GetPortName();
            for (auto& [otherName, otherPort] : right.GetInputPorts())
            {
                auto otherPortName = otherPort->GetPortName();
                if (otherPortName == portName)
                {
                    std::map<std::string, std::string> renameMap = { { name.data(), otherName.data() } };
                    for (const auto& node: left.GetNodes())
                    {
                        node->ApplyNameRemapping(renameMap);
                    }

                    // mark for removal
                    inputPortsToRemove.insert(port);
                    break;
                }
            }
        }

        for (const auto& port : inputPortsToRemove)
        {
            left.RemoveInputPort(port->GetName());
        }

        // outputs
        std::set<std::shared_ptr<ast::OutputPortNode>> outputPortsToRemove;
        for (auto& [name, port] : left.GetOutputPorts())
        {
            auto portName = port->GetPortName();
            for (auto& [otherName, otherPort] : right.GetOutputPorts())
            {
                auto otherPortName = otherPort->GetPortName();
                if (otherPortName == portName)
                {
                    std::map<std::string, std::string> renameMap = { { name.data(), otherName.data() } };
                    for (const auto& node: left.GetNodes())
                    {
                        node->ApplyNameRemapping(renameMap);
                    }

                    // mark for removal
                    outputPortsToRemove.insert(port);
                    break;
                }
            }
        }

        for (const auto& port : outputPortsToRemove)
        {
            left.RemoveOutputPort(port->GetName());
        }
    }

    void CombineLogic(Shader &left, const Shader &right)
    {
        auto main = left.FindMain();
        const auto otherMain = right.FindMain();
        std::vector<std::shared_ptr<ast::ASTNode>> nodesBeforeMain = {};
        std::vector<std::shared_ptr<ast::ASTNode>> nodesAfterMain = {};
        bool hitMain = false;

        for (const auto& node: right.GetNodes())
        {
            if (node == otherMain.second)
            {
                hitMain = true;
                continue;
            }

            if (!hitMain)
            {
                nodesBeforeMain.push_back(node);
            }
            else
            {
                nodesAfterMain.push_back(node);
            }
        }

        for (const auto& node: nodesBeforeMain)
        {
            left.InsertNode(main.first, node);
            main.first++;
        }

        for (const auto& node: otherMain.second->m_Children)
        {
            main.second->m_Children.push_back(node);
        }

        uint32_t offset = main.first + 1u;
        for (const auto& node: nodesAfterMain)
        {
            left.InsertNode(offset, node);
            offset++;
        }
    }

    void MergeRemainingPorts(Shader &left, const Shader &right)
    {
        for (const auto& port: right.GetInputPorts() | std::views::values)
        {
            left.AddInputPort(port);
        }

        for (const auto& port: right.GetOutputPorts() | std::views::values)
        {
            left.AddOutputPort(port);
        }
    }

    void ShaderCombiner::ResolveCombinedShaderPorts(Shader& shader, const ast::ShaderCompileContext& context) const
    {
        auto renderType = render::Renderer::Get<render::Renderer>()->GetRenderAPIType();
        for (auto& [name, port] : shader.GetInputPorts())
        {
            if (shader.GetType() == ShaderType::Vertex)
            {
                uint8_t loc = GetInputLoc(port->GetPortName());
                shader.AddInput(std::make_shared<ast::InputAttributeNode>(loc, port->GetVar(), name.data()));
            }
            else if (shader.GetType() == ShaderType::Fragment)
            {
                std::string varName = port->GetPortName();
                shader.AddInput(std::make_shared<ast::InputNode>(port->GetVar(), varName));
                std::map<std::string, std::string> renameMap = { { name.data(), varName } };
                for (const auto& node : shader.GetNodes())
                {
                    node->ApplyNameRemapping(renameMap);
                }
            }
        }

        for (auto& [name, port] : shader.GetOutputPorts())
        {
            if (port->GetPortName() == "FinalVertexPos")
            {
                for (const auto& node : shader.GetNodes())
                {
                    ForEachChild(node, [port, renderType, context](const std::shared_ptr<ast::ASTNode>& child)
                    {
                        if (const auto& varRefNode = std::dynamic_pointer_cast<ast::VariableReferenceNode>(child))
                        {
                            if (varRefNode->GetName() == port->GetName())
                            {
                                if (renderType == render::RenderAPI::OpenGL || renderType == render::RenderAPI::Vulkan)
                                {
                                    varRefNode->SetName("gl_Position");
                                }
                                else if (renderType == render::RenderAPI::Metal)
                                {
                                    varRefNode->SetName(context.vertexPositionOutputName.data());
                                }
                                else
                                {
                                    SPARK_ASSERT(false, "Unhandled render api type in shader generation.");
                                }
                            }
                        }
                    });
                }
            }
            else if (port->GetPortName() == "FinalFragDepth")
            {
                for (const auto& node : shader.GetNodes())
                {
                    ForEachChild(node, [port, renderType, context](const std::shared_ptr<ast::ASTNode>& child)
                    {
                        if (const auto& varRefNode = std::dynamic_pointer_cast<ast::VariableReferenceNode>(child))
                        {
                            if (varRefNode->GetName() == port->GetName())
                            {
                                if (renderType == render::RenderAPI::OpenGL || renderType == render::RenderAPI::Vulkan)
                                {
                                    varRefNode->SetName("gl_FragDepth");
                                }
                                else if (renderType == render::RenderAPI::Metal)
                                {
                                    SPARK_ASSERT(false, "Not implemented.");
                                }
                                else
                                {
                                    SPARK_ASSERT(false, "Unhandled render api type in shader generation.");
                                }
                            }
                        }
                    });
                }
            }
            else if (shader.GetType() == ShaderType::Fragment)
            {
                shader.AddOutput(std::make_shared<ast::OutputNode>(port->GetVar(), name.data()));
            }
            else if (shader.GetType() == ShaderType::Vertex)
            {
                shader.AddOutput(std::make_shared<ast::OutputNode>(port->GetVar(), port->GetPortName()));
                // names have to match the frag shader.
                std::map<std::string, std::string> renameMap = { { name.data(), port->GetPortName() } };
                for (const auto& node : shader.GetNodes())
                {
                    node->ApplyNameRemapping(renameMap);
                }
            }
        }
    }

    void ShaderCombiner::ForEachChild(const std::shared_ptr<ast::ASTNode>& node,
        const std::function<void(const std::shared_ptr<ast::ASTNode>& node)>& func)
    {
        for (const auto& child : node->m_Children)
        {
            func(child);
            ForEachChild(child, func);
        }
    }

    void CombineUniforms(Shader& leftCopy, const Shader& rightCopy)
    {
        for (const auto& [name, type] : rightCopy.GetUniformVariables())
        {
            if (!leftCopy.HasUniform(name, type.var))
            {
                std::string outError;
                leftCopy.AddUniform(name, type.var, type.internal, type.shared, outError);
            }
        }
    }

    void CombineSettings(Shader& leftCopy, const Shader& rightCopy)
    {
        for (const auto& [name, type] : rightCopy.GetSettingVariables())
        {
            if (!leftCopy.HasSetting(name, type.var))
            {
                std::string outError;
                leftCopy.AddSetting(name, type.var, type.internal, outError);
            }
        }
    }

    ShaderCombiner::ShaderCombiner(const render::VertexBuffer& vb)
        : m_VertexBuffer(vb)
    {

    }

    Shader ShaderCombiner::Combine(const Shader &left, const Shader &right)
    {
        Shader leftCopy = left;
        Shader rightCopy = right;
        FixDuplicateNames(leftCopy, rightCopy);
        ConnectPorts(leftCopy, rightCopy);
        CleanupDuplicatePorts(leftCopy, rightCopy);
        CombineUniforms(leftCopy, rightCopy);
        CombineSettings(leftCopy, rightCopy);
        CombineLogic(leftCopy, rightCopy);
        MergeRemainingPorts(leftCopy, rightCopy);

        return leftCopy;
    }

    uint8_t ShaderCombiner::GetInputLoc(const std::string& inputName) const
    {
        render::VertexStreamType targetType;
        if (inputName == "VertexPos")
        {
            targetType = render::VertexStreamType::Position;
        }
        else if (inputName == "VertexUV")
        {
            targetType = render::VertexStreamType::UV;
        }
        else if (inputName == "VertexNormal")
        {
            targetType = render::VertexStreamType::Normal;
        }
        else if (inputName == "VertexBoneIndices")
        {
            targetType = render::VertexStreamType::BoneIndices;
        }
        else if (inputName == "VertexBoneWeights")
        {
            targetType = render::VertexStreamType::BoneWeights;
        }
        else if (inputName == "VertexColour")
        {
            targetType = render::VertexStreamType::Colour;
        }
        else
        {
            targetType = render::VertexStreamType::Position;
            SPARK_ASSERT(false);
        }

        auto it = m_VertexBuffer.GetVertexStreams().find(targetType);
        SPARK_ASSERT(it != m_VertexBuffer.GetVertexStreams().end());

        return static_cast<uint8_t>(std::distance(m_VertexBuffer.GetVertexStreams().begin(), it));
    }
}
