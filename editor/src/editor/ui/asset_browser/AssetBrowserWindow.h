#pragma once

#include "FileWidget.h"
#include "editor/ui/ToolWindow.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/texture/Texture.h"
#include "engine/math/IntVec2.h"

namespace se::ecs
{
    class World;
}

namespace se::asset
{
    class AssetManager;
    class Font;
}

namespace se::io
{
    struct VFSFile;
}

namespace se::editor::ui::asset_browser
{
    class FileWidget;
    class AssetBrowserWindow : public ToolWindow
    {
    public:
        explicit AssetBrowserWindow(Editor* editor) : ToolWindow(editor) {}
        void ConstructUI() override;
        void DestroyUI() override;
        void Update() override;

        const ecs::Id& GetWindow() const { return m_Window; }
        const std::string& GetActiveFolder() const { return m_ActiveFolder; }

        void SetActiveFolder(const std::string& activeFolder, bool setSelection);
    private:
        void CreateFileContainer();
        void SetViewMode(FileViewMode viewMode);
        void CreateViewModeButton(const ecs::Id& parent);
        void SetViewModeIcon();
        void RebuildFiles();
        void AddFileWidget(const io::VFSFile& file);
        void CreateSearchBar(ecs::World* world, const ecs::Id& parent);
        void UpdateSearch();
        void ClearSearch();

        void CreatePathBar(const asset::AssetReference<asset::Font>& font);
        void CreatePathItem(ecs::World* world,
                            const std::string& name,
                            const std::string& path,
                            const asset::AssetReference<asset::Font>& font);

        ecs::Id m_Window = ecs::InvalidEntity;
        ecs::Id m_FileContainer = ecs::InvalidEntity;
        ecs::Id m_ScrollView = ecs::InvalidEntity;
        ecs::Id m_ViewModeIcon = ecs::InvalidEntity;
        FileViewMode m_ViewMode = FileViewMode::Grid;
        ecs::Id m_GridBG = ecs::InvalidEntity;
        ecs::Id m_PathBarBox = ecs::InvalidEntity;
        std::vector<ecs::Id> m_PathBarItems = {};
        ecs::Id m_SearchText = ecs::InvalidEntity;
        ecs::Id m_SearchPlaceholder = ecs::InvalidEntity;
        ecs::Id m_SearchBackground = ecs::InvalidEntity;
        bool m_SearchActive = false;
        std::string m_SearchFilter = {};
        std::string m_ActiveFolder = "/assets";
        std::vector<std::shared_ptr<FileWidget>> m_FileWidgets = {};
    };
}
