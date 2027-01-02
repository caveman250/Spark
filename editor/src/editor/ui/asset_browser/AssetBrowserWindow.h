#pragma once

#include "FileWidget.h"
#include "editor/ui/ToolWindow.h"
#include "editor/ui/util/SearchFieldUtil.h"
#include "engine/ecs/ecs_fwd.h"
#include "engine/math/Vec3.h"

namespace se::ecs
{
    class World;
}

namespace se::asset
{
    class AssetManager;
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
        void CreateViewModeButtons(const ecs::Id& parent);
        void UpdateViewModeButtons() const;
        void RebuildFiles();
        void AddFileWidget(const io::VFSFile& file);
        void CreateSearchBar(ecs::World* world, const ecs::Id& parent);
        void UpdateSearch();
        void ClearSearch();

        void CreatePathBar();
        ecs::Id CreatePathItem(const std::string& name);
        ecs::Id CreatePathText(const std::string& value, const math::Vec3& colour);
        void CreatePathButton(const std::string& name, const std::string& path, const math::Vec3& colour);
        void CreatePathSeparator();
        void UpdateItemCount() const;

        ecs::Id m_Window = ecs::InvalidEntity;
        ecs::Id m_FileContainer = ecs::InvalidEntity;
        ecs::Id m_ScrollView = ecs::InvalidEntity;
        ecs::Id m_GridButton = ecs::InvalidEntity;
        ecs::Id m_ListButton = ecs::InvalidEntity;
        FileViewMode m_ViewMode = FileViewMode::Grid;
        ecs::Id m_GridBG = ecs::InvalidEntity;
        ecs::Id m_PathBarBox = ecs::InvalidEntity;
        std::vector<ecs::Id> m_PathBarItems = {};
        ecs::Id m_ItemCount = ecs::InvalidEntity;
        util::SearchField m_Search = {};
        std::string m_SearchFilter = {};
        std::string m_ActiveFolder = "/assets";
        std::vector<std::shared_ptr<FileWidget>> m_FileWidgets = {};
    };
}
