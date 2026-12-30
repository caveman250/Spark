#include "EditorModeManager.h"

#include "MaterialEditorMode.h"
#include "MeshEditorMode.h"
#include "ParticleEditorMode.h"
#include "PrefabEditorMode.h"
#include "SceneEditorMode.h"
#include "TextureEditorMode.h"
#include "engine/Application.h"
#include "engine/asset/mesh/Model.h"
#include "engine/asset/shader/GraphShader.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/ecs/Prefab.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"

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
        if (m_Mode->WantsExit() || m_ExitRequested)
        {
            m_ExitRequested = false;
            ExitAssetMode();
        }
        m_Mode->Update();
    }

    void EditorModeManager::EditAsset(const std::shared_ptr<asset::Asset>& asset)
    {
        if (m_Mode->GetEditingAsset() && m_Mode->GetEditingAsset()->m_Path == asset->m_Path)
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
        else if (asset->GetReflectType() == asset::Model::GetReflection() ||
            asset->GetReflectType() == asset::SkinnedModel::GetReflection())
        {
            SetMode(std::make_unique<MeshEditorMode>(m_Editor, asset));
        }
        else if (asset->GetReflectType() == render::Material::GetReflection() ||
            asset->GetReflectType() == render::MaterialInstance::GetReflection() ||
            asset->GetReflectType() == asset::Shader::GetReflection() ||
            asset->GetReflectType() == asset::GraphShader::GetReflection())
        {
            SetMode(std::make_unique<MaterialEditorMode>(m_Editor, asset));
        }
        else if (asset->GetReflectType() == asset::Texture::GetReflection())
        {
            SetMode(std::make_unique<TextureEditorMode>(m_Editor, asset));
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
