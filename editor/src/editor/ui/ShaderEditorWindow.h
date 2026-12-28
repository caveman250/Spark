#pragma once

#include "ShaderDocumentWindow.h"

namespace se::editor::ui
{
    class ShaderEditorWindow : public ShaderDocumentWindow
    {
    public:
        using ShaderDocumentWindow::ShaderDocumentWindow;

        void Update() override;
        void Open(const std::string& text) override;
        std::optional<std::string> GetText() const override;

    protected:
        std::string GetTitle() const override { return "Shader"; }
        ecs::Id CreateContent() override;

    private:
        std::optional<std::string> m_PendingText = {};
        ecs::Id m_CodeEditor = {};
    };
}
