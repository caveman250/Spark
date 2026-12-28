#include "EditorModeManager.h"

#include "ParticleEditorMode.h"
#include "PrefabEditorMode.h"
#include "SceneEditorMode.h"
#include "engine/Application.h"
#include "engine/ecs/Prefab.h"

namespace se::editor::modes
{
    void EditorModeManager::Init(Editor* editor)
    {
        m_Editor = editor;
        m_AssetScene = Application::Get()->GetWorld()->CreateScene("Asset Editor");
        m_Mode = std::make_unique<SceneEditorMode>(editor);
    }

    void EditorModeManager::Update()
    {
        if (m_Mode->WantsExit())
        {
            ExitAssetMode();
        }
        m_Mode->Update();
    }

    void EditorModeManager::EditAsset(const std::shared_ptr<asset::Asset>& asset)
    {
        if (m_Mode->GetEditingAsset() == asset)
        {
            return;
        }

        if (asset->GetReflectType() == ecs::Prefab::GetReflection())
        {
            SetMode(std::make_unique<PrefabEditorMode>(m_Editor, asset));
        }
        else if (asset->GetReflectType() == particles::ParticleSystem::GetReflection())
        {
            SetMode(std::make_unique<ParticleEditorMode>(m_Editor, asset));
        }
    }

    void EditorModeManager::ExitAssetMode()
    {
        if (IsEditingAsset())
        {
            SetMode(std::make_unique<SceneEditorMode>(m_Editor));
        }
    }

    void EditorModeManager::SetMode(std::unique_ptr<EditorMode> mode)
    {
        m_Mode->Exit();
        m_Mode = std::move(mode);
        m_Mode->Enter();
    }
}
