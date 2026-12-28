#pragma once

#include "ShaderDocumentWindow.h"
#include "engine/asset/shader/graph/ShaderGraph.h"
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

    protected:
        std::string GetTitle() const override { return "Shader Graph"; }
        ecs::Id CreateContent() override;

    private:
        using Menu = std::vector<std::pair<std::string, std::function<void()>>>;

        void SyncView(se::ui::components::NodeGraphComponent& view) const;
        void ApplyView(const se::ui::components::NodeGraphComponent& view);
        void Modify(const std::function<void(asset::shader::graph::ShaderGraph&)>& change);
        void Undo();
        void Redo();
        void ShowMenu(Menu options);
        void ShowNodeMenu(int nodeId);
        void ShowAddMenu(const math::Vec2& position);
        void ShowPortMenu(int nodeId);
        void PressField(int nodeId, int field);
        void CommitField(int nodeId, int field, const std::string& text);
        std::function<void()> AddNodeOption(asset::shader::graph::ShaderGraphNodeKind kind, const std::string& name, const math::Vec2& position);

        asset::shader::graph::ShaderGraph m_Graph = {};
        std::vector<std::string> m_UndoStack = {};
        std::vector<std::string> m_RedoStack = {};
        std::shared_ptr<bool> m_Alive = std::make_shared<bool>(true);
        ecs::Id m_NodeGraph = {};
        bool m_ViewDirty = false;
    };
}
