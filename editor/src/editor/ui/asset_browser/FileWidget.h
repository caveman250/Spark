#pragma once

#include "spark.h"
#include "editor/ui/util/AssetTypeUtil.h"
#include "engine/asset/texture/Texture.h"
#include "engine/io/VFS.h"

namespace se::editor::ui::asset_browser
{
    class AssetBrowserWindow;

    enum class FileViewMode
    {
        Grid,
        List
    };

    class FileWidget
    {
    public:
        static std::shared_ptr<FileWidget> CreateFileWidget(const io::VFSFile& file, const std::shared_ptr<AssetBrowserWindow>& assetBrowser, FileViewMode viewMode);

        const ecs::Id& GetId() const { return m_Id; }
        const io::VFSFile& GetFile() const { return m_File; }
        void SetFile(const io::VFSFile& file) { m_File = file; }

        void Update();
    private:
        template <typename T>
        void SetImage(const T& texture, float size) const;
        void UpdateThumbnail();
        void UpdateSelection();
        static void BeginRename(const ecs::Id& labelEntity, const std::string& fileName);
        static void StopEditingLabel(const ecs::Id& labelEntity, FileViewMode viewMode);
        static void DoRename(const std::string& newName, const io::VFSFile& file);
        void EndRename(const std::string& newName);
        static void DuplicateFile(const io::VFSFile& file, const std::weak_ptr<AssetBrowserWindow>& weakAssetBrowser);
        static void DeleteFile(const io::VFSFile& file, const std::weak_ptr<AssetBrowserWindow>& weakAssetBrowser);

        ecs::Id m_Id = {};
        ecs::Id m_Label = {};
        ecs::Id m_Image = {};
        ecs::Id m_ThumbnailBackground = {};
        util::AssetTypeInfo m_Type = {};
        bool m_Selected = false;
        std::shared_ptr<asset::Texture> m_Thumbnail = nullptr;
        FileViewMode m_ViewMode = FileViewMode::Grid;
        io::VFSFile m_File = {};
    };
}