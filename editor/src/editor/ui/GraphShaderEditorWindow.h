#pragma once

#include "ShaderDocumentWindow.h"
#include "ShaderNodeProperties.h"
#include "util/ShaderGraphDeclarationsUtil.h"
#include "util/ShaderGraphLocalsUtil.h"
#include "engine/asset/shader/graph/ShaderGraph.h"
#include "engine/asset/shader/graph/ShaderGraphNodes.h"
#include "engine/ui/components/NodeGraphComponent.h"

namespace se::editor::ui
{
    class GraphShaderEditorWindow : public ShaderDocumentWindow
    {
    public:
        using ShaderDocumentWindow::ShaderDocumentWindow;

        void Update() override;
        void Open(const std::string& text) override;
        std::optional<std::string> GetText() const override;

        const std::vector<asset::shader::graph::ShaderGraphConstant>& GetConstants() const { return m_Graph.constants; }
        void AddConstant();
        void SetConstant(size_t index, const asset::shader::graph::ShaderGraphConstant& constant);
        void RemoveConstant(size_t index);

        std::vector<util::ShaderDeclaration> GetDeclarations() const;
        void AddDeclaration(bool setting);
        void SetDeclaration(bool setting, const std::string& name, util::DeclarationField field, const std::string& value);
        void RemoveDeclaration(bool setting, const std::string& name);
        std::vector<util::LocalScope> GetLocalScopes() const;
        void AddLocal(int container, const std::string& section);
        void SetLocal(int local, util::LocalField field, const std::string& text);
        void RemoveLocal(int local);

        void SetPropertyCache(std::shared_ptr<ShaderNodePropertyCache> cache) { m_Properties = std::move(cache); }
        std::pair<std::string, PropertyList> GetSelectionProperties(const std::string& currentKey);

        std::vector<std::string> GetFunctionNames() const;
        const std::string& GetActiveFunction() const { return m_Function; }
        void OpenFunction(const std::string& name);
        void AddFunction();
        void RenameFunction(const std::string& name, const std::string& newName);
        void RemoveFunction(const std::string& name);

    protected:
        std::string GetTitle() const override { return "Shader Graph"; }
        ecs::Id CreateContent() override;

    private:
        using Menu = std::vector<std::pair<std::string, std::function<void()>>>;

        void ApplyView(const se::ui::components::NodeGraphComponent& view);
        void Modify(const std::function<void(asset::shader::graph::ShaderGraph&)>& change);
        void Undo();
        void Redo();
        void ShowMenu(Menu options);
        void ShowNodeMenu(int nodeId);
        void ShowAddMenu(const math::Vec2& position);
        void DeleteNode(int nodeId);
        void SplitLink(const se::ui::components::NodeGraphLink& link, const math::Vec2& position);
        void CommitField(int nodeId, const std::string& text);
        void SyncProperties();
        void ApplyProperties(int nodeId, const ShaderNodeProperties& properties, const ShaderNodeValues& values);
        void SetPort(int nodeId, const std::string& port, bool enabled);
        void SetParameters(int nodeId, std::vector<std::pair<std::string, std::string>> parameters);
        int AddNode(asset::shader::graph::ShaderGraph& shaderGraph, asset::shader::graph::ShaderGraphNodeKind kind,
                    const std::string& name, const math::Vec2& position) const;
        std::function<void()> AddNodeOption(asset::shader::graph::ShaderGraphNodeKind kind, const std::string& name, const math::Vec2& position);

        asset::shader::graph::ShaderGraph m_Graph = {};
        mutable std::optional<std::string> m_Text = {};
        std::vector<std::string> m_UndoStack = {};
        std::vector<std::string> m_RedoStack = {};
        std::shared_ptr<bool> m_Alive = std::make_shared<bool>(true);
        ecs::Id m_NodeGraph = {};
        bool m_ViewDirty = false;
        std::string m_Function = {};
        std::string m_ViewFunction = {};
        int m_AddParent = 0;
        std::string m_AddSection = {};
        std::shared_ptr<ShaderNodePropertyCache> m_Properties = std::make_shared<ShaderNodePropertyCache>();
    };
}
