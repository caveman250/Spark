#include "ShaderDocumentWindow.h"

#include "editor/Editor.h"
#include "editor/ui/util/ExitModeButtonUtil.h"
#include "engine/Application.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui
{
    void ShaderDocumentWindow::ConstructUI()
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
                                              GetTitle(),
                                              scene,
                                              m_OnClose);
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        util::CreateExitModeButton(scene, titleArea, GetTitle());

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

        const ecs::Id content = CreateContent();
        world->AddChild(contentArea, content);
    }

    void ShaderDocumentWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
    }

    void ShaderDocumentWindow::SetStatus(const std::string& status, const bool isError)
    {
        m_Status = status;
        m_StatusIsError = isError;
    }

    void ShaderDocumentWindow::Update()
    {
        auto world = Application::Get()->GetWorld();
        if (auto* status = world->GetComponent<se::ui::components::TextComponent>(m_StatusText))
        {
            status->text = m_Status;
            status->textColour = m_StatusIsError ? math::Vec3(1.f, 0.4f, 0.4f) : math::Vec3(0.75f, 0.75f, 0.75f);
        }
    }
}
