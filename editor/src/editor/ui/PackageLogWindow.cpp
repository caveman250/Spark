#include "PackageLogWindow.h"

#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "editor/ui/util/ButtonUtil.h"
#include "editor/ui/util/FloatingWindowUtil.h"
#include "engine/Application.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/CodeEditorLayout.h"
#include "engine/ui/util/CodeEditorUtil.h"
#include "engine/ui/util/WindowUtil.h"
#include "platform/MouseCursorUtil.h"

namespace se::editor::ui
{
    static constexpr float ButtonRowHeight = 40.f;

    static void AppendText(se::ui::components::CodeEditorComponent& log, const std::string_view text)
    {
        const auto sanitised = se::ui::util::SanitiseCodeText(std::string(text));
        for (const char c : sanitised)
        {
            if (c == '\n')
            {
                log.lines.emplace_back();
            }
            else
            {
                log.lines.back() += c;
            }
        }
        log.textRevision++;
        log.meshDirty = true;
    }

    void PackageLogWindow::Update()
    {
        auto* world = Application::Get()->GetWorld();
        auto* log = world->GetComponent<se::ui::components::CodeEditorComponent>(m_Log);
        const auto& text = m_Editor->GetPackageLog();
        if (!log || text.size() == m_ShownLength)
        {
            return;
        }

        const auto metrics = se::ui::util::GetCodeEditorMetrics(*log);
        const auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(m_Log);
        if (!metrics || transform->rect.size.y <= 0)
        {
            return;
        }

        const auto bottom = [&]
        {
            const float contentHeight = static_cast<float>(log->lines.size() + 1) * metrics->lineHeight;
            return std::max(0.f, contentHeight - static_cast<float>(transform->rect.size.y));
        };
        const bool following = log->scroll.y >= bottom() - metrics->lineHeight;

        AppendText(*log, std::string_view(text).substr(m_ShownLength));
        m_ShownLength = text.size();

        if (following)
        {
            log->scroll.y = bottom();
        }
    }

    void PackageLogWindow::ConstructUI()
    {
        auto* world = Application::Get()->GetWorld();
        auto* editor = m_Editor;
        const ecs::Id scene = editor->GetEditorScene();

        m_InputBlocker = world->CreateEntity(scene, "Input Blocker");
        world->AddComponent<se::ui::components::WidgetComponent>(m_InputBlocker);
        world->AddComponent<se::ui::components::MouseInputComponent>(m_InputBlocker)->buttonMask = 0xFFFFFFFF;
        world->AddComponent<se::ui::components::KeyInputComponent>(m_InputBlocker)->keyMask = input::Key::Unknown;
        auto* blockerTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_InputBlocker);
        blockerTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
        auto* blockerImage = world->AddComponent<se::ui::components::ImageComponent>(m_InputBlocker);
        blockerImage->materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_inputblocker.sass");
        blockerTransform->layer = -999;
        blockerTransform->needsLayout = true;

        se::ui::components::RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComp;
        se::ui::components::TitleBarComponent* titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        const ecs::Id window = se::ui::util::CreateWindow(&windowTransform,
                                                          &windowComp,
                                                          &titleBarComp,
                                                          contentArea,
                                                          titleArea,
                                                          "Package",
                                                          scene,
                                                          [editor] { editor->ClosePackageLog(); });
        windowTransform->anchors = { 0.15f, 0.85f, 0.15f, 0.85f };
        util::StyleFloatingWindow(window, titleArea, contentArea);
        world->AddChild(m_InputBlocker, window);

        m_Log = world->CreateEntity(scene, "Package Log");
        world->AddComponent<se::ui::components::WidgetComponent>(m_Log);
        auto* logTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_Log);
        logTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        logTransform->maxY = ButtonRowHeight;
        world->AddComponent<se::ui::components::MouseInputComponent>(m_Log)->receivesScrollEvents = true;
        world->AddComponent<se::ui::components::KeyInputComponent>(m_Log)->keyMask = input::Key::Unknown;
        auto* log = world->AddComponent<se::ui::components::CodeEditorComponent>(m_Log);
        log->font = style::FontPath;
        log->readOnly = true;
        world->AddChild(contentArea, m_Log);

        const ecs::Id button = util::CreateButton({
            .parent = contentArea,
            .name = "Close Button",
            .anchors = { .left = 1.f, .right = 1.f, .top = 1.f, .bottom = 1.f },
            .minX = 90.f,
            .maxX = 10.f,
            .minY = 32.f,
            .maxY = 8.f,
            .onClick = [editor] { editor->ClosePackageLog(); }
        });
        util::AddButtonLabel(button, "Close", 5.f);
    }

    void PackageLogWindow::DestroyUI()
    {
        MouseCursorUtil::SetMouseCursor(MouseCursor::Arrow);
        Application::Get()->GetWorld()->DestroyEntity(m_InputBlocker);
    }
}
