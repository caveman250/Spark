#pragma once

#include <future>
#include <mutex>
#include <string_view>

#include "GizmoManager.h"
#include "modes/EditorModeManager.h"
#include "engine/ecs/Prefab.h"
#include "singleton_components/EditorShortcutsComponent.h"
#include "ui/asset_browser/AssetBrowserWindow.h"
#include "ui/ViewportWindow.h"
#include "ui/PropertiesWindow.h"
#include "startup/StartupManager.h"
#include "thumbnails/ThumbnailCache.h"
#include "ui/OutlineWindow.h"
#include "engine/ecs/World.h"
#include "platform/Process.h"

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
        class PackageLogWindow;
        class ToolbarWindow;
        class StatusBarWindow;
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
        void InitWithoutUI();
        void Update();
        void Render();
        void Shutdown();

        modes::EditorModeManager& GetModeManager() { return m_ModeManager; }
        const modes::EditorModeManager& GetModeManager() const { return m_ModeManager; }
        const ecs::Id& GetEditorScene() const;
        const ecs::Id& GetLoadedScene() const;
        const std::string& GetScenePath() const { return m_ScenePath; }
        void LoadScene(const std::string& path);
        const ecs::Id& GetSelectedEntity() const;
        void SelectEntity(const ecs::Id& id, bool force = false);
        const std::vector<ecs::Id>& GetSelectedEntities() const { return m_SelectedEntities; }
        void SelectEntities(std::vector<ecs::Id> ids);
        reflect::ObjectBase* GetSelectedSingletonComponent() const;
        void SelectSingletonComponent(reflect::ObjectBase* comp, bool force = false);
        const std::shared_ptr<asset::Asset>& GetSelectedAsset() const;
        void SelectAsset(const std::shared_ptr<asset::Asset>& asset, bool force = false);
        void DeSelectAll();
        void ClearSelection();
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
        size_t GetAssetRenderGroup() const { return m_AssetRenderGroup; }
        const render::FrameBufferHandle& GetAssetFrameBuffer() const { return m_AssetFrameBuffer; }
        size_t GetActiveRenderGroup() const;
        const render::FrameBufferHandle& GetActiveFrameBuffer() const;
        size_t GetRenderGroupForScene(const ecs::Id& scene) const;

        void SetCameraTransform(const math::Vec3& pos, const math::Vec3& rot) const;
        void RestoreSceneCamera() const;
        void ShowLeftPanel(const ecs::Id& window);
        void ShowOutline();
        void HideLeftPanel();
        bool SplitLeftPanel(const ecs::Id& window);
        void SplitRightPanel(const ecs::Id& window);
        void UnsplitRightPanel();
        ui::PropertiesWindow& GetPropertiesWindow() const { return *m_PropertiesWindow; }
        void OpenPropertiesWindow(ui::PropertiesTarget target);
        void RefreshProperties() { m_ForceSelection = true; }
        void UnsplitLeftPanel();
        // The viewport must be inside the left split view.
        void ShowViewportDocument(const ecs::Id& window, bool showViewport = true);
        void HideViewportDocument();
        ui::OutlineWindow& GetOutlineWindow() const { return *m_OutlineWindow; }
        void SaveLoadedScene();
        se::ui::Rect GetViewportRect() const { return m_ViewportWindow && !m_ViewportHidden ? m_ViewportWindow->GetViewportScreenspaceRect() : se::ui::Rect{}; }
        ecs::Id GetViewportImage() const { return m_ViewportWindow ? m_ViewportWindow->GetViewportImage() : ecs::Id(ecs::InvalidEntity); }
        bool IsGameUIVisible() const { return !m_ViewportWindow || m_ViewportWindow->IsUIVisible(); }
        void OnViewportSizeChanged(int x, int y);

        void ToggleGameMode();
        int GetPlayerCount() const { return m_PlayerCount; }
        void SetPlayerCount(int count);
        static constexpr int MaxPlayers = 16;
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
        void Package(std::string_view architecture);
        void ClosePackageLog();
        const std::string& GetPackageLog() const { return m_PackageLog; }

    private:
        void SaveScene();
        void StartMultiplayer();
        void StopMultiplayer();
        void LoadDefaultMap();
        void CreateEditorPlane();
        float CreateMainMenuBar(float top);

        void UpdatePackaging();

        void LoadPrefs();
        void SavePrefs();

        modes::EditorModeManager m_ModeManager = {};
        startup::StartupManager m_StartupManager = {};
        GizmoManager m_GizmoManager = {};
        thumbnails::ThumbnailCache m_ThumbnailCache = {};

        ui::OutlineWindow* m_OutlineWindow = nullptr;
        ui::PropertiesWindow* m_PropertiesWindow = nullptr;
        std::vector<std::pair<size_t, std::unique_ptr<ui::PropertiesWindow>>> m_PinnedPropertiesWindows = {};
        std::vector<size_t> m_ClosedPropertiesWindows = {};
        size_t m_NextPropertiesWindow = 0;
        ecs::Id m_RootSplitView = ecs::InvalidEntity;
        ecs::Id m_RightSplitView = ecs::InvalidEntity;
        float m_RightSliderPos = 0.5f;
        ui::ViewportWindow* m_ViewportWindow = nullptr;
        ui::ToolbarWindow* m_ToolbarWindow = nullptr;
        ui::StatusBarWindow* m_StatusBarWindow = nullptr;
        std::shared_ptr<ui::asset_browser::AssetBrowserWindow> m_AssetBrowserWindow = nullptr;
        ui::ProjectSettingsWindow* m_ProjectSettingsWindow = nullptr;
        ui::profiler::ProfilerWindow* m_ProfilerWindow = nullptr;

        ecs::Id m_LoadedScene = ecs::InvalidEntity;
        std::string m_ScenePath = {};
        ecs::Id m_EditorScene = ecs::InvalidEntity;
        ecs::Id m_LeftSplitView = ecs::InvalidEntity;
        ecs::Id m_LeftPanel = ecs::InvalidEntity;
        ecs::Id m_ContentSplitView = ecs::InvalidEntity;
        ecs::Id m_ViewportSplitView = ecs::InvalidEntity;
        ecs::Id m_ViewportDocument = ecs::InvalidEntity;
        ecs::Id m_DocumentLeftPanel = ecs::InvalidEntity;
        ecs::Id m_PanelSplitView = ecs::InvalidEntity;
        bool m_ViewportHidden = false;
        float m_DocumentSliderPos = 0.35f;
        float m_PanelSliderPos = 0.4f;
        bool m_LeftPanelHidden = false;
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
        size_t m_AssetRenderGroup = 0;
        render::FrameBufferHandle m_AssetFrameBuffer = {};

        ecs::Id m_Camera = {};

        bool m_GameMode = false;
        bool m_DefaultMapPending = true;
        bool m_StandaloneProfiler = false;
        bool m_HasUI = true;
        bool m_Multiplayer = false;
        std::vector<ecs::Id> m_ScenesBeforePlay;
        int m_PlayerCount = 1;
        std::vector<int64_t> m_ClientProcesses;
        ui::PackageLogWindow* m_PackageLogWindow = nullptr;
        std::string m_PackageLog;
        std::mutex m_PackageOutputMutex;
        std::string m_PendingPackageOutput;
        std::future<std::string> m_Packaging;

        // cut/copy/paste
        ecs::Id m_EntityToCopy = ecs::InvalidEntity;
        ecs::Prefab m_CutEntity = {};

        // Serialized
        float m_SplitViewSlider0 = 0.3f;
        float m_SplitViewSlider1 = 0.6f;
        float m_SplitViewSlider2 = 0.7f;
        math::Vec3 m_EditorCameraPos = math::Vec3(7.2f, 5.7f, 12.9f);
        math::Vec3 m_EditorCameraRot = math::Vec3(7.2f, 5.7f, 12.9f);
    };
}
