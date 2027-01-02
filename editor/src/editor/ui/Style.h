#pragma once

#include "engine/math/Vec3.h"

namespace se::editor::ui::style
{
    inline constexpr const char* FontPath = "/engine_assets/fonts/CascadiaCode.sass";

    inline constexpr int FontSizeSmall = 12;
    inline constexpr int FontSize = 14;
    inline constexpr int FontSizeLarge = 16;
    inline constexpr int FontSizeTitle = 18;

    inline const math::Vec3 TextColour = { 1.f };
    inline const math::Vec3 PropertyNameColour = { 0.84f };
    inline const math::Vec3 ToolTextColour = { 0.8f };
    inline const math::Vec3 StatusColour = { 0.75f };
    inline const math::Vec3 SecondaryTextColour = { 0.59f };
    inline const math::Vec3 PlaceholderColour = { 0.5f };
    inline const math::Vec3 ErrorColour = { 1.f, 0.4f, 0.4f };
    inline const math::Vec3 FolderColour = { 0.95f, 0.8f, 0.35f };
    inline const math::Vec3 PrefabColour = { 0.2f, 0.8f, 1.f };
}
