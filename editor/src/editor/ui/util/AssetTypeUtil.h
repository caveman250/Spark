#pragma once

#include "engine/math/Vec3.h"

#include <string>

namespace se::reflect
{
    struct Type;
}

namespace se::editor::ui::util
{
    struct AssetTypeInfo
    {
        std::string name = {};
        math::Vec3 colour = {};
        std::string icon = {};
        std::string largeIcon = {};
    };

    AssetTypeInfo GetAssetTypeInfo(const reflect::Type* type);
    AssetTypeInfo GetFolderTypeInfo();
}
