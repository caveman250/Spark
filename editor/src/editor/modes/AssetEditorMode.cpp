#include "AssetEditorMode.h"

#include "editor/Editor.h"
#include "editor/Transactions.h"
#include "engine/Application.h"

namespace se::editor::modes
{
    void AssetEditorMode::Enter()
    {
        m_TransactionPosition = Transactions::Get()->GetPosition();
        m_Editor->ClearSelection();
        m_Root = CreateRootEntity();
        m_Editor->SetCameraTransform(GetCameraPos(), { -0.27f, 3.64f, 0.f });
    }

    void AssetEditorMode::Exit()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Root);
        Transactions::Get()->DiscardFrom(m_TransactionPosition);
        m_Editor->ClearSelection();
        m_Editor->RestoreSceneCamera();
    }
}
