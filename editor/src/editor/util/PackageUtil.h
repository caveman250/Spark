#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace se::editor::util
{
    std::string PackageGame(const std::function<void(std::string_view)>& onOutput);
}
