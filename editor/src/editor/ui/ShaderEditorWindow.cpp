#include "ShaderEditorWindow.h"

#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "engine/Application.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/SslHighlightComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/CodeEditorUtil.h"

namespace se::editor::ui
{
    ecs::Id ShaderEditorWindow::CreateContent()
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        m_CodeEditor = world->CreateEntity(scene, "Code Editor");
        world->AddComponent<se::ui::components::WidgetComponent>(m_CodeEditor);
        auto* editorTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_CodeEditor);
        editorTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        editorTransform->maxY = StatusHeight;
        auto* mouse = world->AddComponent<se::ui::components::MouseInputComponent>(m_CodeEditor);
        mouse->receivesScrollEvents = true;
        world->AddComponent<se::ui::components::KeyInputComponent>(m_CodeEditor)->keyMask = input::Key::Unknown;
        auto* codeEditor = world->AddComponent<se::ui::components::CodeEditorComponent>(m_CodeEditor);
        codeEditor->font = style::FontPath;
        codeEditor->onSaveRequested.Subscribe([onSave = m_OnSave]() { onSave(); });
        world->AddComponent<se::ui::components::SslHighlightComponent>(m_CodeEditor);
        return m_CodeEditor;
    }

    void ShaderEditorWindow::Open(const std::string& text)
    {
        m_PendingText = text;
    }

    std::optional<std::string> ShaderEditorWindow::GetText() const
    {
        const auto* codeEditor = Application::Get()->GetWorld()->GetComponent<se::ui::components::CodeEditorComponent>(m_CodeEditor);
        if (m_PendingText || !codeEditor)
        {
            return std::nullopt;
        }
        return se::ui::util::GetCodeText(*codeEditor);
    }

    void ShaderEditorWindow::Update()
    {
        auto world = Application::Get()->GetWorld();
        auto* codeEditor = world->GetComponent<se::ui::components::CodeEditorComponent>(m_CodeEditor);
        if (m_PendingText && codeEditor)
        {
            se::ui::util::SetCodeText(*codeEditor, *m_PendingText);
            m_PendingText.reset();
        }

        ShaderDocumentWindow::Update();
    }
}
