#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace se::editor::ui
{
    constexpr uint64_t OutlineRoot = 0;
    constexpr uint64_t OutlineFolderBit = 1ull << 63;

    struct OutlineItem
    {
        uint64_t id = OutlineRoot;
        std::string folderName = {};
        bool collapsed = false;
        std::vector<OutlineItem> children = {};

        bool operator==(const OutlineItem&) const = default;
    };

    struct OutlineLayout
    {
        OutlineItem root = {};
        uint64_t nextFolder = 1;
    };

    struct OutlineEntity
    {
        uint64_t id = 0;
        uint64_t parent = OutlineRoot;
        std::string name = {};
        bool isPrefabReference = false;
    };

    struct OutlinePlacement
    {
        uint64_t container = OutlineRoot;
        uint64_t before = OutlineRoot;
        OutlineItem item = {};
    };
}
