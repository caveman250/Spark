#pragma once

#include "ToolWindow.h"
#include "spark.h"

namespace se::editor::ui
{
    class ShaderEditorWindow : public ToolWindow
    {
    public:
        ShaderEditorWindow(Editor* editor, std::function<void()> onSave, std::function<void()> onClose)
            : ToolWindow(editor)
            , m_OnSave(std::move(onSave))
            , m_OnClose(std::move(onClose))
        {}

        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

        void Open(const std::string& text);
        void SetStatus(const std::string& status, bool isError);
        std::optional<std::string> GetText() const;
        const ecs::Id& GetWindow() const { return m_Window; }

    private:
        std::function<void()> m_OnSave = {};
        std::function<void()> m_OnClose = {};
        std::optional<std::string> m_PendingText = {};
        std::string m_Status = {};
        bool m_StatusIsError = false;
        ecs::Id m_Window = {};
        ecs::Id m_CodeEditor = {};
        ecs::Id m_StatusText = {};
    };
}
