#include "ShaderEditorWindow.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/SslHighlightComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/CodeEditorUtil.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui
{
    static constexpr float StatusHeight = 24.f;

    void ShaderEditorWindow::ConstructUI()
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        se::ui::components::RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComp;
        se::ui::components::TitleBarComponent* titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        m_Window = se::ui::util::CreateWindow(&windowTransform,
                                              &windowComp,
                                              &titleBarComp,
                                              contentArea,
                                              titleArea,
                                              "Shader",
                                              scene,
                                              m_OnClose);
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };

        m_CodeEditor = world->CreateEntity(scene, "Code Editor");
        world->AddComponent<se::ui::components::WidgetComponent>(m_CodeEditor);
        auto* editorTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_CodeEditor);
        editorTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        editorTransform->maxY = StatusHeight;
        auto* mouse = world->AddComponent<se::ui::components::MouseInputComponent>(m_CodeEditor);
        mouse->receivesScrollEvents = true;
        world->AddComponent<se::ui::components::KeyInputComponent>(m_CodeEditor)->keyMask = input::Key::Unknown;
        auto* codeEditor = world->AddComponent<se::ui::components::CodeEditorComponent>(m_CodeEditor);
        codeEditor->font = "/engine_assets/fonts/CascadiaCode.sass";
        codeEditor->onSaveRequested.Subscribe([onSave = m_OnSave]() { onSave(); });
        world->AddComponent<se::ui::components::SslHighlightComponent>(m_CodeEditor);
        world->AddChild(contentArea, m_CodeEditor);

        m_StatusText = world->CreateEntity(scene, "Shader Status");
        world->AddComponent<se::ui::components::WidgetComponent>(m_StatusText);
        auto* statusTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_StatusText);
        statusTransform->anchors = { .left = 0.f, .right = 1.f, .top = 1.f, .bottom = 1.f };
        statusTransform->minX = 6.f;
        statusTransform->minY = StatusHeight;
        statusTransform->maxY = 0.f;
        auto* status = world->AddComponent<se::ui::components::TextComponent>(m_StatusText);
        status->font = "/engine_assets/fonts/CascadiaCode.sass";
        status->fontSize = 14;
        status->wrap = se::ui::text::WrapMode::Crop;
        world->AddChild(contentArea, m_StatusText);
    }

    void ShaderEditorWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
    }

    void ShaderEditorWindow::Open(const std::string& text)
    {
        m_PendingText = text;
    }

    void ShaderEditorWindow::SetStatus(const std::string& status, const bool isError)
    {
        m_Status = status;
        m_StatusIsError = isError;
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

        if (auto* status = world->GetComponent<se::ui::components::TextComponent>(m_StatusText))
        {
            status->text = m_Status;
            status->textColour = m_StatusIsError ? math::Vec3(1.f, 0.4f, 0.4f) : math::Vec3(0.75f, 0.75f, 0.75f);
        }
    }
}
