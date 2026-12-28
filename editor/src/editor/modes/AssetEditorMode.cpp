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
        m_Editor->SetCameraTransform(GetCameraPos(), GetCameraRot());
    }

    void AssetEditorMode::Exit()
    {
        if (m_Root != ecs::InvalidEntity)
        {
            Application::Get()->GetWorld()->DestroyEntity(m_Root);
        }
        Transactions::Get()->DiscardFrom(m_TransactionPosition);
        m_Editor->ClearSelection();
        m_Editor->RestoreSceneCamera();
    }
}
