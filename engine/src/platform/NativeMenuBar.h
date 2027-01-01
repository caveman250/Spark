#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace se
{
    using NativeMenuItems = std::vector<std::pair<std::string, std::function<void()>>>;

    class NativeMenuBar
    {
    public:
        static bool IsSupported();

        static void AddMenu(const std::string& title, const NativeMenuItems& items);

        static void AddAppMenuItems(const NativeMenuItems& items);
    };
}
