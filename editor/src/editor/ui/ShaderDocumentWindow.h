#pragma once

#include "ToolWindow.h"
#include "spark.h"

namespace se::editor::ui
{
    class ShaderDocumentWindow : public ToolWindow
    {
    public:
        ShaderDocumentWindow(Editor* editor, std::function<void()> onSave, std::function<void()> onClose)
            : ToolWindow(editor)
            , m_OnSave(std::move(onSave))
            , m_OnClose(std::move(onClose))
        {}

        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

        virtual void Open(const std::string& text) = 0;
        virtual std::optional<std::string> GetText() const = 0;
        void SetStatus(const std::string& status, bool isError);
        const ecs::Id& GetWindow() const { return m_Window; }

    protected:
        static constexpr float StatusHeight = 24.f;

        virtual std::string GetTitle() const = 0;
        virtual ecs::Id CreateContent() = 0;

        std::function<void()> m_OnSave = {};

    private:
        std::function<void()> m_OnClose = {};
        std::string m_Status = {};
        bool m_StatusIsError = false;
        ecs::Id m_Window = {};
        ecs::Id m_StatusText = {};
    };
}
