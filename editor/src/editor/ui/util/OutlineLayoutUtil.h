#pragma once

#include "editor/ui/OutlineLayout.h"
#include "engine/ecs/SceneOutlineItem.h"

namespace se::editor::ui::util
{
    bool IsOutlineFolder(uint64_t id);
    OutlineItem* FindOutlineItem(OutlineItem& item, uint64_t id);
    OutlineItem* FindOutlineContainer(OutlineItem& item, uint64_t id);

    void SyncOutline(OutlineLayout& layout, const std::vector<OutlineEntity>& entities);

    void AddOutlineFolder(OutlineLayout& layout, uint64_t container, const std::string& name, uint64_t before = OutlineRoot);
    void RemoveOutlineFolder(OutlineLayout& layout, uint64_t folder);

    bool CanMoveOutlineItem(OutlineLayout& layout, uint64_t id, uint64_t container);
    bool MoveOutlineItem(OutlineLayout& layout, uint64_t id, uint64_t container, uint64_t before);

    OutlinePlacement CaptureOutlinePlacement(OutlineLayout& layout, const std::vector<uint64_t>& subtree);
    void RestoreOutlinePlacement(OutlineLayout& layout, const std::vector<uint64_t>& subtree, const OutlinePlacement& placement);

    void CollectOutlineEntities(const OutlineItem& item, std::vector<uint64_t>& entities);
    void RenumberOutline(OutlineItem& item, const std::unordered_map<uint64_t, uint64_t>& numbers);
    std::unordered_map<uint64_t, uint64_t> BuildRenumbering(std::span<const ecs::Id> captured, std::span<const ecs::Id> current);

    std::vector<ecs::SceneOutlineItem> FlattenOutline(const OutlineLayout& layout);
    OutlineLayout BuildOutline(const std::vector<ecs::SceneOutlineItem>& items);
}
