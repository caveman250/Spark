#include "AssetUtil.h"

#include "engine/asset/Asset.h"
#include "engine/io/VFS.h"
#include "engine/reflect/Reflect.h"
#include "engine/string/util/StringUtil.h"

namespace se::asset::util
{
    std::string GetSourcePath(std::string assetPath, const std::string& fileExt)
    {
        constexpr const char* engineAssets = "/engine_assets";
        constexpr const char* engineSourceAssets = "/engine_source_assets";
        constexpr const char* appAssets = "/assets";
        constexpr const char* appSourceAssets = "/source_assets";
        if (assetPath.starts_with(engineAssets))
        {
            assetPath.replace(0, string::util::ConstLength(engineAssets), engineSourceAssets);
        }
        else if (assetPath.starts_with(appAssets))
        {
            assetPath.replace(0, string::util::ConstLength(appAssets), appSourceAssets);
        }

        if (assetPath.ends_with(".sass"))
        {
            assetPath.replace(assetPath.size() - 5,  5, fileExt);
        }

        return assetPath;
    }

    std::string GetAssetBuiltPath(std::string assetPath)
    {
        constexpr const char* engineAssets = "/engine_assets";
        constexpr const char* engineSourceAssets = "/engine_source_assets";
        constexpr const char* appAssets = "/assets";
        constexpr const char* appSourceAssets = "/source_assets";
        if (assetPath.starts_with(engineSourceAssets))
        {
            assetPath.replace(0, string::util::ConstLength(engineSourceAssets), engineAssets);
        }
        else if (assetPath.starts_with(appSourceAssets))
        {
            assetPath.replace(0, string::util::ConstLength(appSourceAssets), appAssets);
        }

        auto extensionIt = assetPath.find_last_of(".");
        assetPath.replace(extensionIt, assetPath.length() - extensionIt, ".sass");

        return assetPath;
    }

    bool IsAssetOfType(const reflect::Type* type, const reflect::Type* requested)
    {
        return type == requested || (requested->get_derived_types && std::ranges::contains(requested->GetDerivedTypes(), type));
    }

    std::vector<std::string> GetAssetPathsOfType(const reflect::Type* assetType)
    {
        std::vector<std::string> ret = {};
        for (const char* dir : { "/assets", "/engine_assets" })
        {
            io::VFS::Get().ForEachFile(dir, true, [&ret, assetType](const io::VFSFile& file)
            {
                if (file.isDirectory || !file.fullPath.ends_with(".sass"))
                {
                    return;
                }

                const auto db = binary::Database::Load(file.fullPath, true);
                if (IsAssetOfType(reflect::TypeFromString(db->GetRoot().GetStruct().GetName()), assetType))
                {
                    ret.push_back(file.fullPath);
                }
            });
        }

        return ret;
    }

    std::string AssetNameFromPath(const std::string& path)
    {
        const auto slash = path.find_last_of('/');
        const auto extension = path.find_last_of('.');
        return std::format("{}  ({})", path.substr(slash + 1, extension - slash - 1), path.substr(1, slash - 1));
    }
}
