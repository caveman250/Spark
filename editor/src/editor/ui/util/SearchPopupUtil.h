#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/reflect/Reflect.h"

namespace se::editor::ui
{
    struct SearchPopupEntry
    {
        std::string label = {};
        std::string value = {};
    };

    struct SearchPopupUtil
    {
        ecs::Id root = ecs::InvalidEntity;
        ecs::Id search = ecs::InvalidEntity;
        ecs::Id scrollView = ecs::InvalidEntity;
        ecs::Id list = ecs::InvalidEntity;
        std::vector<SearchPopupEntry> entries = {};
        std::string filter = {};
        bool focused = false;
        std::shared_ptr<bool> isOpen = {};
        std::shared_ptr<std::optional<std::string>> selection = {};
    };

    SearchPopupUtil OpenSearchPopup(std::vector<SearchPopupEntry> entries, const math::IntVec2& mousePos);
    SearchPopupUtil OpenAssetSearchPopup(const reflect::Type* assetType, const math::IntVec2& mousePos);
    std::optional<std::string> UpdateSearchPopup(SearchPopupUtil& picker);
}
