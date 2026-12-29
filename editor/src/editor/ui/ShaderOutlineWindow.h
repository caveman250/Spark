#pragma once

#include "ToolWindow.h"
#include "spark.h"

namespace se::editor::ui
{
    class GraphShaderEditorWindow;

    class ShaderOutlineWindow : public ToolWindow
    {
    public:
        ShaderOutlineWindow(Editor* editor, GraphShaderEditorWindow* graph, std::function<void()> onClose)
            : ToolWindow(editor)
            , m_Graph(graph)
            , m_OnClose(std::move(onClose))
        {}

        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;
        const ecs::Id& GetWindow() const { return m_Window; }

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

        struct FunctionRow
        {
            ecs::Id row;
            ecs::Id label;
        };

        struct Section
        {
            ecs::Id header;
            ecs::Id list;
        };

        Section CreateSection(const ecs::Id& parent, const std::string& title, std::function<void()> onAdd);
        ConstantRow AddConstantRow(size_t index, bool collapsed);
        FunctionRow AddFunctionRow(size_t index);
        void CommitConstant(size_t index, std::string Constant::* member, const std::string& text);
        void ShowFunctionMenu(size_t index);
        void ClickFunction(size_t index);
        void RefreshConstants();
        void RefreshFunctions();
        void Invalidate(const Section& section);
        void UpdateFunctionClicks();

        GraphShaderEditorWindow* m_Graph = nullptr;
        std::function<void()> m_OnClose = {};
        std::shared_ptr<bool> m_Alive = std::make_shared<bool>(true);
        ecs::Id m_Window = {};
        Section m_ConstantSection = {};
        Section m_FunctionSection = {};
        std::vector<Constant> m_Constants = {};
        std::vector<ConstantRow> m_ConstantRows = {};
        ecs::Id m_NoConstants = {};
        std::vector<std::string> m_Functions = {};
        std::vector<FunctionRow> m_FunctionRows = {};
        std::string m_ActiveFunction = {};
        std::optional<size_t> m_Renaming = {};
        size_t m_LastClicked = 0;
        std::time_t m_LastClickTime = 0;
    };
}
