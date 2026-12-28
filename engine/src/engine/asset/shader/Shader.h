#pragma once
#include "ast/ASTNode.h"
#include "ast/InputNode.h"
#include "ast/InputPortNode.h"
#include "ast/OutputPortNode.h"
#include "ast/OutputNode.h"
#include "spark.h"
#include "ast/Types.h"
#include "ast/Variable.h"
#include "engine/asset/Asset.h"
#include "engine/reflect/Reflect.h"
#include "ast/FunctionNode.h"

namespace se::asset::shader::compiler
{
    class Parser;
}
namespace se::asset::shader::ast
{
    class MainNode;
    class InputNode;
    class OutputNode;
    class InputPortNode;
    class OutputPortNode;
    class ASTNode;
}
namespace se::asset
{
    namespace shader
    {
        class ShaderCompiler;
    }

    class AstScope
    {
    public:
        AstScope() {}
        AstScope(const std::shared_ptr<shader::ast::ASTNode>& node) : m_Node(node) {}
        std::shared_ptr<shader::ast::ASTNode> m_Node;

        std::map<std::string, shader::ast::Variable> m_Variables;
    };

    SPARK_ENUM()
    enum class ShaderType
    {
        Vertex,
        Fragment
    };

    struct SerializedVariable : reflect::ObjectBase
    {
        SPARK_CLASS()

        SerializedVariable() = default;
        SerializedVariable(const shader::ast::Variable& _var, bool _internal, bool _shared = false)
            : var(_var), internal(_internal), shared(_shared)
        {

        }

        SPARK_MEMBER(Serialized)
        shader::ast::Variable var = {};

        SPARK_MEMBER(Serialized)
        bool internal = false;

        SPARK_MEMBER(Serialized)
        bool shared = false;
    };

    struct FunctionSignature : reflect::ObjectBase
    {
        SPARK_CLASS()
        FunctionSignature() = default;

        FunctionSignature(const shader::ast::AstType& _type, std::vector<shader::ast::FunctionParam> _params)
            : returnType(_type), params(_params)
        {

        }

        SPARK_MEMBER(Serialized)
        shader::ast::AstType returnType = shader::ast::AstType::Void;

        SPARK_MEMBER(Serialized)
        std::vector<shader::ast::FunctionParam> params;
    };

    class Shader : public Asset
    {
        SPARK_CLASS()

        Shader() = default;
        Shader(const Shader& rhs);
        Shader& operator=(const Shader& rhs);

        struct ShaderVariable
        {
            shader::ast::AstType type;
            int arraySizeConstant = 0;
            std::string arraySizeVariable = {};
        };

        std::optional<ShaderVariable> FindVariable(const std::string& name) const;
        const std::map<std::string, std::shared_ptr<shader::ast::InputNode>>& GetInputs() const { return m_Inputs; }
        const std::map<std::string, std::shared_ptr<shader::ast::OutputNode>>& GetOutputs() const { return m_Outputs; }
        const std::map<std::string, std::shared_ptr<shader::ast::InputPortNode>>& GetInputPorts() const { return m_InputPorts; }
        const std::map<std::string, std::shared_ptr<shader::ast::OutputPortNode>>& GetOutputPorts() const { return m_OutputPorts; }
        const std::vector<std::shared_ptr<shader::ast::ASTNode>>& GetNodes() const { return m_AstNodes; }
        std::map<std::string, shader::ast::Variable>& GetGlobalVariables() { return m_GlobalVariables; }
        const std::map<std::string, SerializedVariable>& GetUniformVariables() const { return m_Uniforms; }
        const std::map<std::string, SerializedVariable>& GetSettingVariables() const { return m_Settings; }
        std::vector<AstScope>& GetScopeStack() { return m_ScopeStack; }

        void AddInputPort(const std::shared_ptr<shader::ast::InputPortNode>& node);
        void AddOutputPort(const std::shared_ptr<shader::ast::OutputPortNode>& node);
        void RemoveInputPort(const std::string& varName);
        void RemoveOutputPort(const std::string& varName);
        void AddInput(const std::shared_ptr<shader::ast::InputNode>& node);
        void AddOutput(const std::shared_ptr<shader::ast::OutputNode>& node);

        bool RegisterFunction(const std::string& name, const FunctionSignature& sig, std::string& outError);
        std::optional<FunctionSignature> FindFunction(const std::string& name) const;
        const std::map<std::string, FunctionSignature>& GetFunctions() const { return m_Functions; }

        template <typename T, typename... Args>
        std::shared_ptr<T> AddNode(Args&&... args);
        std::shared_ptr<shader::ast::ASTNode> AddNode(shader::ast::ASTNode* node);
        void PushScope(const std::shared_ptr<shader::ast::ASTNode>& node);
        void PopScope();
        uint8_t ScopeDepth() { return static_cast<uint8_t>(m_ScopeStack.size()); }
        bool IsMainDeclared() { return m_MainDeclared; }
        bool IsMainCurrentScope();

        std::pair<uint32_t, std::shared_ptr<shader::ast::MainNode>> FindMain() const;

        const std::shared_ptr<shader::ast::InputPortNode>& FindInputPort(const std::string& name) const;
        const std::shared_ptr<shader::ast::InputPortNode>& FindInputPortByPortName(const std::string& portName) const;
        const std::shared_ptr<shader::ast::OutputPortNode>& FindOutputPort(const std::string& name) const;
        const std::shared_ptr<shader::ast::OutputPortNode>& FindOutputPortByPortName(const std::string& portName) const;
        const std::shared_ptr<shader::ast::InputNode>& FindInput(const std::string& name) const;
        const std::shared_ptr<shader::ast::OutputNode>& FindOutput(const std::string& name) const;
        bool RecordVariableForScope(const std::string& name, const shader::ast::Variable& var, std::string& outError);
        bool AddUniform(const std::string& name, const shader::ast::Variable& var, bool internal, bool shared, std::string& outError);
        bool HasUniform(const std::string& name) const;
        bool AddSetting(const std::string& name, const shader::ast::Variable& var, bool internal, std::string& outError);

        void InsertNode(size_t at, const std::shared_ptr<shader::ast::ASTNode>& node);
        bool HasUniform(const std::string& name, const shader::ast::Variable& type);
        bool HasSetting(const std::string& name, const shader::ast::Variable& type);

#if SPARK_EDITOR
        uint32_t GetRevision() const { return m_Revision; }
        void IncrementRevision() { m_Revision++; }

#endif
        void SetType(ShaderType type) { m_Type = type; }
        ShaderType GetType() const { return m_Type; }

    protected:
        SPARK_MEMBER(Serialized)
        ShaderType m_Type = {};

        SPARK_MEMBER()
        bool m_MainDeclared = false;

        SPARK_MEMBER(Serialized)
        std::map<std::string, std::shared_ptr<shader::ast::InputPortNode>> m_InputPorts;

        SPARK_MEMBER(Serialized)
        std::map<std::string, std::shared_ptr<shader::ast::OutputPortNode>> m_OutputPorts;

        SPARK_MEMBER()
        std::map<std::string, std::shared_ptr<shader::ast::InputNode>> m_Inputs;

        SPARK_MEMBER()
        std::map<std::string, std::shared_ptr<shader::ast::OutputNode>> m_Outputs;

        SPARK_MEMBER(Serialized)
        std::vector<std::shared_ptr<shader::ast::ASTNode>> m_AstNodes;

        std::vector<AstScope> m_ScopeStack;
#if SPARK_EDITOR
        uint32_t m_Revision = 0;
#endif

        SPARK_MEMBER(Serialized)
        std::map<std::string, SerializedVariable> m_Uniforms;

        SPARK_MEMBER(Serialized)
        std::map<std::string, shader::ast::Variable> m_GlobalVariables;

        SPARK_MEMBER(Serialized)
        std::map<std::string, SerializedVariable> m_Settings;

        SPARK_MEMBER(Serialized)
        std::map<std::string, FunctionSignature> m_Functions;

        friend class shader::ShaderCompiler;
    };

    template <typename T, typename ... Args>
    std::shared_ptr<T> Shader::AddNode(Args&&... args)
    {
        T t = T(std::forward<Args>(args)...);
        return std::static_pointer_cast<T>(AddNode(&t));
    }
}
