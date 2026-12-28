#pragma once

#include "EditorMode.h"
#include "GizmoManager.h"
#include "engine/ecs/Prefab.h"
#include "singleton_components/EditorShortcutsComponent.h"
#include "ui/asset_browser/AssetBrowserWindow.h"
#include "ui/ViewportWindow.h"
#include "ui/PropertiesWindow.h"
#include "startup/StartupManager.h"
#include "thumbnails/ThumbnailCache.h"
#include "ui/OutlineWindow.h"
#include "engine/ecs/World.h"

namespace se::asset
{
    struct StaticMesh;
    class Asset;
}

namespace se::render
{
    class FrameBuffer;
}

namespace se::editor
{
    namespace ui::profiler
    {
        class ProfilerWindow;
    }

    namespace ui
    {
        class ProjectSettingsWindow;
    }

    namespace components
    {
        enum class RotationAxis;
    }

    class Editor
    {
    public:
        void Init();
        void InitStandaloneProfiler();
        void Update();
        void Render();
        void Shutdown();

        EditorMode GetMode() const { return m_Mode; }
        const ecs::Id& GetEditorScene() const;
        const ecs::Id& GetPrefabEditorScene() const;
        const ecs::Id& GetLoadedScene() const;
        const ecs::Id& GetEditingPrefabRoot() const { return m_EditingPrefabRoot; }
        const std::shared_ptr<asset::Asset>& GetEditingPrefabAsset() const { return m_EditingPrefabAsset; }
        void LoadScene(const std::string& path);
        void EditPrefab(const std::shared_ptr<asset::Asset>& asset);
        const ecs::Id& GetSelectedEntity() const;
        void SelectEntity(const ecs::Id& id, bool force = false);
        const std::vector<ecs::Id>& GetSelectedEntities() const { return m_SelectedEntities; }
        void SelectEntities(std::vector<ecs::Id> ids);
        reflect::ObjectBase* GetSelectedSingletonComponent() const;
        void SelectSingletonComponent(reflect::ObjectBase* comp, bool force = false);
        const std::shared_ptr<asset::Asset>& GetSelectedAsset() const;
        void SelectAsset(const std::shared_ptr<asset::Asset>& asset, bool force = false);
        void DeSelectAll();
        void OnEntitiesChanged() const;

        void Copy();
        void Cut();
        void Paste();
        void Delete();
        void DeleteEntities(const std::vector<ecs::Id>& entities);
        bool HasValidCopySelection() const;
        bool HasValidPasteTarget() const;

        size_t GetOffscreenRenderGroup() const { return m_OffscreenRenderGroup; }
        const render::FrameBufferHandle& GetFrameBuffer() const { return m_FrameBuffer; }
        size_t GetPrefabRenderGroup() const { return m_PrefabRenderGroup; }
        const render::FrameBufferHandle& GetPrefabFrameBuffer() const { return m_PrefabFrameBuffer; }
        se::ui::Rect GetViewportRect() const { return m_ViewportWindow ? m_ViewportWindow->GetViewportScreenspaceRect() : se::ui::Rect{}; }
        ecs::Id GetViewportImage() const { return m_ViewportWindow ? m_ViewportWindow->GetViewportImage() : ecs::Id(ecs::InvalidEntity); }
        bool IsGameUIVisible() const { return !m_ViewportWindow || m_ViewportWindow->IsUIVisible(); }
        void OnViewportSizeChanged(int x, int y);

        void ToggleGameMode();
        bool InGameMode() const { return m_GameMode; }

        GizmoManager& GetGizmoManager() { return m_GizmoManager; }
        thumbnails::ThumbnailCache& GetThumbnailCache() { return m_ThumbnailCache; }

        std::shared_ptr<ui::asset_browser::AssetBrowserWindow> GetAssetBrowserWindow() const { return m_AssetBrowserWindow; }
        static std::string DuplicateAsset(const std::shared_ptr<asset::Asset>& asset);
        static void SaveAsset(const std::shared_ptr<asset::Asset>& asset);
        void DeleteAsset(const std::shared_ptr<asset::Asset>& asset);
        void RestoreAsset(const std::shared_ptr<asset::Asset>& asset, const std::shared_ptr<asset::meta::MetaData>& meta);
        void RenameAsset(const std::shared_ptr<asset::Asset>& asset, const std::string& newPath);
        void SaveAll();

        void OpenProjectSettings();
        void CloseProjectSettings();
        void OpenProfiler();
        void CloseProfiler();

    private:
        void SaveScene();
        void LoadDefaultMap();
        void CreateEditorPlane();
        float CreateMainMenuBar();
        void ExitPrefabMode();

        void LoadPrefs();
        void SavePrefs();

        EditorMode m_Mode = {};
        startup::StartupManager m_StartupManager = {};
        GizmoManager m_GizmoManager = {};
        thumbnails::ThumbnailCache m_ThumbnailCache = {};

        ui::OutlineWindow* m_OutlineWindow = nullptr;
        ui::PropertiesWindow* m_PropertiesWindow = nullptr;
        ui::ViewportWindow* m_ViewportWindow = nullptr;
        std::shared_ptr<ui::asset_browser::AssetBrowserWindow> m_AssetBrowserWindow = nullptr;
        ui::ProjectSettingsWindow* m_ProjectSettingsWindow = nullptr;
        ui::profiler::ProfilerWindow* m_ProfilerWindow = nullptr;

        ecs::Id m_LoadedScene = ecs::InvalidEntity;
        std::string m_ScenePath = {};
        ecs::Id m_EditorScene = ecs::InvalidEntity;
        ecs::Id m_PrefabEditorScene = ecs::InvalidEntity;
        ecs::Id m_Plane = ecs::InvalidEntity;

        std::vector<ecs::Id> m_LastSelectedEntities = {};
        std::vector<ecs::Id> m_SelectedEntities = {};
        reflect::ObjectBase* m_SelectedSingletonComp = nullptr;
        reflect::ObjectBase* m_LastSelectedSingletonComp = nullptr;
        std::shared_ptr<asset::Asset> m_SelectedAsset = nullptr;
        std::shared_ptr<asset::Asset> m_LastSelectedAsset = nullptr;
        bool m_ForceSelection = false;

        size_t m_OffscreenRenderGroup = 0;
        render::FrameBufferHandle m_FrameBuffer = {};
        size_t m_PrefabRenderGroup = 0;
        render::FrameBufferHandle m_PrefabFrameBuffer = {};

        ecs::Id m_Camera = {};

        bool m_GameMode = false;
        bool m_DefaultMapPending = true;
        bool m_StandaloneProfiler = false;

        // cut/copy/paste
        ecs::Id m_EntityToCopy = ecs::InvalidEntity;
        ecs::Prefab m_CutEntity = {};
        ecs::Id m_EditingPrefabRoot = {};
        std::shared_ptr<asset::Asset> m_EditingPrefabAsset = {};

        // Serialized
        float m_SplitViewSlider0 = 0.3f;
        float m_SplitViewSlider1 = 0.6f;
        float m_SplitViewSlider2 = 0.7f;
        math::Vec3 m_EditorCameraPos = math::Vec3(7.2f, 5.7f, 12.9f);
        math::Vec3 m_EditorCameraRot = math::Vec3(7.2f, 5.7f, 12.9f);
    };
}
