#pragma once

#include "ToolWindow.h"
#include "util/ShaderPanelUtil.h"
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
        struct FunctionRow
        {
            ecs::Id row;
            ecs::Id label;
        };

        FunctionRow AddFunctionRow(size_t index);
        void ShowFunctionMenu(size_t index);
        void RefreshFunctions();
        void UpdateFunctionClicks();

        GraphShaderEditorWindow* m_Graph = nullptr;
        std::function<void()> m_OnClose = {};
        std::shared_ptr<bool> m_Alive = std::make_shared<bool>(true);
        ecs::Id m_Window = {};
        util::Section m_FunctionSection = {};
        std::vector<std::string> m_Functions = {};
        std::vector<FunctionRow> m_FunctionRows = {};
        std::string m_ActiveFunction = {};
        std::optional<size_t> m_Renaming = {};
    };
}
