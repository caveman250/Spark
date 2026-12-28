#include "EditorMode.h"

#include "editor/Editor.h"
#include "engine/Application.h"

namespace se::editor::modes
{
    void EditorMode::OnPlayPressed()
    {
        auto* world = Application::Get()->GetWorld();
        if (world->Paused())
        {
            world->TogglePause();
        }
        m_Editor->ToggleGameMode();
    }

    void EditorMode::OnPausePressed()
    {
        auto* world = Application::Get()->GetWorld();
        if (world->Paused() || m_Editor->InGameMode())
        {
            world->TogglePause();
        }
    }

    bool EditorMode::IsPaused() const
    {
        return Application::Get()->GetWorld()->Paused();
    }
}
