#pragma once

#include "spark.h"
#include "engine/reflect/Reflect.h"

namespace se::asset::util
{
    std::string GetSourcePath(std::string assetPath, const std::string& fileExt);
    std::string GetAssetBuiltPath(std::string assetPath);
    bool IsAssetOfType(const reflect::Type* type, const reflect::Type* requested);
    std::vector<std::string> GetAssetPathsOfType(const reflect::Type* assetType);
    std::string AssetNameFromPath(const std::string& path);
}
