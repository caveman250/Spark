#pragma once

#include "util/ShaderGraphDeclarationsUtil.h"
#include "util/ShaderGraphLocalsUtil.h"
#include "util/ShaderPanelUtil.h"
#include "spark.h"

namespace se::editor
{
    class Editor;
}

namespace se::editor::ui
{
    class GraphShaderEditorWindow;

    class ShaderVariablesPanel
    {
    public:
        ShaderVariablesPanel(Editor* editor, GraphShaderEditorWindow* graph)
            : m_Editor(editor)
            , m_Graph(graph)
        {}

        void ConstructUI(const ecs::Id& parent);
        void DestroyUI();
        void Update();

    private:
        struct Constant
        {
            std::string type;
            std::string name;
            std::string value;

            bool operator==(const Constant&) const = default;
        };

        struct ConstantRow
        {
            ecs::Id element;
            ecs::Id header;
            ecs::Id title;
            ecs::Id name;
            ecs::Id value;
        };

        struct RowToggle
        {
            std::string label = {};
            bool checked = false;
            std::function<void()> toggle = {};
        };

        struct RowActions
        {
            std::function<void(const std::string&)> name = {};
            std::function<void(const std::string&)> type = {};
            std::function<void(const std::string&)> value = {};
            std::function<void()> remove = {};
            std::vector<std::string> types = {};
            std::string valueLabel = "value";
            std::vector<RowToggle> toggles = {};
        };

        struct LocalList
        {
            util::Section section;
            std::vector<std::pair<int, ConstantRow>> rows;
        };

        ConstantRow AddVariableRow(const ecs::Id& list, const Constant& variable, bool collapsed, RowActions actions);
        ConstantRow AddConstantRow(size_t index, bool collapsed);
        void CommitConstant(size_t index, std::string Constant::* member, const std::string& text);
        void RefreshConstants();
        void RefreshDeclarations();
        void RefreshLocals();

        Editor* m_Editor = nullptr;
        GraphShaderEditorWindow* m_Graph = nullptr;
        std::shared_ptr<bool> m_Alive = {};
        ecs::Id m_Root = {};
        std::vector<util::ShaderDeclaration> m_Declarations = {};
        std::vector<LocalList> m_DeclarationLists = {};
        std::vector<std::string> m_DeclarationRows = {};
        bool m_DeclarationsStale = false;
        util::Section m_LocalSection = {};
        std::vector<util::LocalScope> m_Scopes = {};
        std::vector<LocalList> m_Locals = {};
        bool m_LocalsStale = false;
        util::Section m_ConstantSection = {};
        std::vector<Constant> m_Constants = {};
        std::vector<ConstantRow> m_ConstantRows = {};
        ecs::Id m_NoConstants = {};
    };
}
