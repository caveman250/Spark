#pragma once

#include "EditorMode.h"

namespace se::editor::modes
{
    class EditorModeManager
    {
    public:
        void Init(Editor* editor);
        void Update();

        EditorMode& GetMode() const { return *m_Mode; }
        bool IsEditingAsset() const { return m_Mode && m_Mode->IsEditingAsset(); }
        bool IsEditingPrefab() const { return m_Mode && m_Mode->IsEditingPrefab(); }
        const ecs::Id& GetAssetScene() const { return m_AssetScene; }

        void EditAsset(const std::shared_ptr<asset::Asset>& asset);
        void ExitAssetMode();
        void RequestExit() { m_ExitRequested = true; }

    private:
        void SetMode(std::unique_ptr<EditorMode> mode);

        Editor* m_Editor = nullptr;
        std::unique_ptr<EditorMode> m_Mode = nullptr;
        ecs::Id m_AssetScene = ecs::InvalidEntity;
        bool m_ExitRequested = false;
    };
}
