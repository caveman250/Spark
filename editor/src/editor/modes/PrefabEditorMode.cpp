#include "PrefabEditorMode.h"

#include "editor/Editor.h"
#include "editor/ui/OutlineWindow.h"
#include "engine/Application.h"
#include "engine/ecs/Prefab.h"

namespace se::editor::modes
{
    void PrefabEditorMode::Enter()
    {
        AssetEditorMode::Enter();

        auto& outline = m_Editor->GetOutlineWindow();
        outline.ResetPrefabLayout();
        outline.RebuildOutline();
        m_Editor->SelectEntity(m_Root);
    }

    void PrefabEditorMode::Save()
    {
        auto* world = Application::Get()->GetWorld();
        auto& existingPrefab = *std::static_pointer_cast<ecs::Prefab>(m_Asset);
        const ecs::Prefab newPrefab = world->CreatePrefabFromEntity(m_Root);
        existingPrefab.m_Entities = newPrefab.m_Entities;
        existingPrefab.m_Outline = m_Editor->GetOutlineWindow().GetPrefabOutline();
        Editor::SaveAsset(m_Asset);
    }

    ecs::Id PrefabEditorMode::CreateRootEntity()
    {
        auto* world = Application::Get()->GetWorld();
        return world->InstantiatePrefab(m_Editor->GetModeManager().GetAssetScene(), std::static_pointer_cast<ecs::Prefab>(m_Asset)).GetEntity();
    }
}
