#include "SceneEditorMode.h"

#include "editor/Editor.h"
#include "engine/asset/util/AssetUtil.h"
#include "engine/ecs/SceneSaveData.h"
#include "engine/geo/CollisionSettings.h"
#include "engine/project/ProjectSettings.h"

namespace se::editor::modes
{
    void SceneEditorMode::Save()
    {
        m_Editor->SaveLoadedScene();

        const auto& selectedAsset = m_Editor->GetSelectedAsset();
        if (selectedAsset && selectedAsset->GetReflectType() != ecs::SceneSaveData::GetReflection())
        {
            Editor::SaveAsset(selectedAsset);
        }

        auto db = reflect::SerialiseType<geo::CollisionSettings>(&geo::CollisionSettings::Get());
        db->Save("/config/collision_settings.sass");

        auto projectDb = reflect::SerialiseType<project::ProjectSettings>(&project::ProjectSettings::Get());
        projectDb->Save("/config/project_settings.sass");

        auto multiplayerDb = reflect::SerialiseType<project::MultiplayerSettings>(&project::MultiplayerSettings::Get());
        multiplayerDb->Save("/config/multiplayer_settings.sass");
    }
}
