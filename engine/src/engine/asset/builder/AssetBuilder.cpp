#include "AssetBuilder.h"
#include "Blueprint.h"
#include "FBXBlueprint.h"
#include "FontBlueprint.h"
#include "GraphShaderBlueprint.h"
#include "JsonBlueprint.h"
#include "ShaderBlueprint.h"
#include "TextureBlueprint.h"
#include "engine/io/VFS.h"
#include "engine/string/util/StringUtil.h"

namespace se::asset::builder
{
    static std::vector<std::unique_ptr<Blueprint>> CreateBlueprints()
    {
        std::vector<std::unique_ptr<Blueprint>> blueprints;
        blueprints.push_back(std::make_unique<TextureBlueprint>());
        blueprints.push_back(std::make_unique<FBXBlueprint>());
        blueprints.push_back(std::make_unique<ShaderBlueprint>());
        blueprints.push_back(std::make_unique<FontBlueprint>());
        blueprints.push_back(std::make_unique<JsonBlueprint>());
#if SPARK_EDITOR
        blueprints.push_back(std::make_unique<GraphShaderBlueprint>());
#endif
        return blueprints;
    }

    std::vector<std::unique_ptr<Blueprint>> s_AssetBlueprints = CreateBlueprints();

    bool AssetBuilder::IsRelevantFile(const std::string &assetPath)
    {
        const std::string lowerAssetPath = string::util::ToLower(assetPath);
        for (const auto& bp : s_AssetBlueprints)
        {
            if (std::regex_match(lowerAssetPath, bp->GetFilePattern()))
            {
               return true;
            }
        }

        return false;
    }

    bool AssetBuilder::IsOutOfDate(const std::string& assetPath, Blueprint* bp, const std::string& outputPath)
    {
        auto& vfs = io::VFS::Get();
        if (!vfs.Exists(outputPath) || vfs.GetLastModified(outputPath) < vfs.GetLastModified(assetPath))
        {
            return true;
        }

        if (bp->IsOutOfDate(assetPath, outputPath))
        {
            return true;
        }

        return false;
    }

    Blueprint* AssetBuilder::GetBlueprintForAsset(const std::string& assetPath)
    {
        for (const auto& bp : s_AssetBlueprints)
        {
            std::string lowerAssetPath = string::util::ToLower(assetPath);
            if (std::regex_match(lowerAssetPath, bp->GetFilePattern()))
            {
                return bp.get();
            }
        }

        return nullptr;
    }

    void AssetBuilder::ProcessAsset(const std::string& path, const std::string& outputPath)
    {
        const auto* bp = GetBlueprintForAsset(path);

        debug::Log::Info("Processing asset {}...", path);
        for (const auto& builtAsset : bp->BuildAsset(path, outputPath))
        {
            if (!builtAsset.fileNameSuffix.empty())
            {
                auto newOutputPath = outputPath;
                const auto extensionIt = newOutputPath.find_last_of(".");
                newOutputPath.insert(extensionIt, builtAsset.fileNameSuffix);
                builtAsset.db->Save(newOutputPath);

                // std::string jsonPth = outputPath;
                // jsonPth = jsonPth.replace(jsonPth.length() - 5, 5, ".json");
                // io::VFS::Get().WriteText(jsonPth, builtAsset.db->ToJson().dump(4));
            }
            else
            {
                builtAsset.db->Save(outputPath);

                // std::string jsonPth = outputPathBase;
                // jsonPth = jsonPth.replace(jsonPth.length() - 5, 5, ".json");
                // io::VFS::Get().WriteText(jsonPth, builtAsset.db->ToJson().dump(4));
            }
        }
    }
}
