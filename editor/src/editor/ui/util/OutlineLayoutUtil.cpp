#include "OutlineLayoutUtil.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace se::editor::ui::util
{
    bool IsOutlineFolder(const uint64_t id)
    {
        return (id & OutlineFolderBit) != 0;
    }

    OutlineItem* FindOutlineItem(OutlineItem& item, const uint64_t id)
    {
        if (item.id == id)
        {
            return &item;
        }

        for (auto& child : item.children)
        {
            if (auto* found = FindOutlineItem(child, id))
            {
                return found;
            }
        }
        return nullptr;
    }

    OutlineItem* FindOutlineContainer(OutlineItem& item, const uint64_t id)
    {
        for (auto& child : item.children)
        {
            if (child.id == id)
            {
                return &item;
            }

            if (auto* found = FindOutlineContainer(child, id))
            {
                return found;
            }
        }
        return nullptr;
    }

    static void Prune(OutlineItem& item,
                      const uint64_t scope,
                      const std::unordered_map<uint64_t, const OutlineEntity*>& alive,
                      std::unordered_map<uint64_t, OutlineItem>& orphans)
    {
        std::vector<OutlineItem> kept;
        kept.reserve(item.children.size());
        for (auto& child : item.children)
        {
            if (IsOutlineFolder(child.id))
            {
                Prune(child, scope, alive, orphans);
                kept.push_back(std::move(child));
                continue;
            }

            const auto it = alive.find(child.id);
            if (it == alive.end())
            {
                continue;
            }

            Prune(child, child.id, alive, orphans);
            if (it->second->parent == scope)
            {
                kept.push_back(std::move(child));
            }
            else
            {
                orphans.insert_or_assign(child.id, std::move(child));
            }
        }
        item.children = std::move(kept);
    }

    static void CollectIds(const OutlineItem& item, std::unordered_set<uint64_t>& ids)
    {
        ids.insert(item.id);
        for (const auto& child : item.children)
        {
            CollectIds(child, ids);
        }
    }

    static void AppendMissing(OutlineItem& item,
                              const std::unordered_map<uint64_t, std::vector<uint64_t>>& missing,
                              std::unordered_map<uint64_t, OutlineItem>& orphans)
    {
        if (const auto it = missing.find(item.id); it != missing.end())
        {
            for (const uint64_t id : it->second)
            {
                const auto orphan = orphans.find(id);
                item.children.push_back(orphan != orphans.end() ? std::move(orphan->second) : OutlineItem{ .id = id });
            }
        }

        for (auto& child : item.children)
        {
            AppendMissing(child, missing, orphans);
        }
    }

    void SyncOutline(OutlineLayout& layout, const std::vector<OutlineEntity>& entities)
    {
        std::unordered_map<uint64_t, const OutlineEntity*> alive;
        for (const auto& entity : entities)
        {
            alive.emplace(entity.id, &entity);
        }

        std::unordered_map<uint64_t, OutlineItem> orphans;
        Prune(layout.root, OutlineRoot, alive, orphans);

        std::unordered_set<uint64_t> present;
        CollectIds(layout.root, present);
        for (const auto& [id, orphan] : orphans)
        {
            for (const auto& child : orphan.children)
            {
                CollectIds(child, present);
            }
        }

        std::unordered_map<uint64_t, std::vector<uint64_t>> missing;
        for (const auto& entity : entities)
        {
            if (!present.contains(entity.id))
            {
                missing[entity.parent].push_back(entity.id);
            }
        }
        AppendMissing(layout.root, missing, orphans);
    }

    void AddOutlineFolder(OutlineLayout& layout, const uint64_t container, const std::string& name, const uint64_t before)
    {
        if (auto* item = FindOutlineItem(layout.root, container))
        {
            const auto position = std::ranges::find(item->children, before, &OutlineItem::id);
            item->children.insert(position, { .id = OutlineFolderBit | layout.nextFolder++, .folderName = name });
        }
    }

    void RemoveOutlineFolder(OutlineLayout& layout, const uint64_t folder)
    {
        auto* container = FindOutlineContainer(layout.root, folder);
        if (!container || !IsOutlineFolder(folder))
        {
            return;
        }

        auto it = std::ranges::find(container->children, folder, &OutlineItem::id);
        std::vector<OutlineItem> children = std::move(it->children);
        it = container->children.erase(it);
        container->children.insert(it, std::make_move_iterator(children.begin()), std::make_move_iterator(children.end()));
    }

    static uint64_t FindScope(const OutlineItem& item, const uint64_t id, const uint64_t scope, bool& found)
    {
        const uint64_t innerScope = IsOutlineFolder(item.id) ? scope : item.id;
        if (item.id == id)
        {
            found = true;
            return innerScope;
        }

        for (const auto& child : item.children)
        {
            const uint64_t result = FindScope(child, id, innerScope, found);
            if (found)
            {
                return result;
            }
        }
        return OutlineRoot;
    }

    bool CanMoveOutlineItem(OutlineLayout& layout, const uint64_t id, const uint64_t container)
    {
        auto* item = FindOutlineItem(layout.root, id);
        const auto* currentContainer = FindOutlineContainer(layout.root, id);
        if (!item || !currentContainer || FindOutlineItem(*item, container))
        {
            return false;
        }

        bool foundCurrent = false;
        bool foundTarget = false;
        const uint64_t currentScope = FindScope(layout.root, currentContainer->id, OutlineRoot, foundCurrent);
        const uint64_t targetScope = FindScope(layout.root, container, OutlineRoot, foundTarget);
        return foundTarget && currentScope == targetScope;
    }

    bool MoveOutlineItem(OutlineLayout& layout, const uint64_t id, const uint64_t container, const uint64_t before)
    {
        if (id == before || !CanMoveOutlineItem(layout, id, container))
        {
            return false;
        }

        auto* source = FindOutlineContainer(layout.root, id);
        const auto it = std::ranges::find(source->children, id, &OutlineItem::id);
        OutlineItem item = std::move(*it);
        source->children.erase(it);

        auto* target = FindOutlineItem(layout.root, container);
        const auto position = std::ranges::find(target->children, before, &OutlineItem::id);
        target->children.insert(position, std::move(item));
        return true;
    }

    static void RemapEntities(OutlineItem& item, const std::unordered_map<uint64_t, uint64_t>& remap)
    {
        if (!IsOutlineFolder(item.id))
        {
            const auto it = remap.find(item.id);
            item.id = it != remap.end() ? it->second : OutlineRoot;
        }

        std::erase_if(item.children, [&remap](const OutlineItem& child)
        {
            return !IsOutlineFolder(child.id) && !remap.contains(child.id);
        });
        for (auto& child : item.children)
        {
            RemapEntities(child, remap);
        }
    }

    OutlinePlacement CaptureOutlinePlacement(OutlineLayout& layout, const std::vector<uint64_t>& subtree)
    {
        OutlinePlacement placement = {};
        const uint64_t id = subtree.front();
        const auto* container = FindOutlineContainer(layout.root, id);
        if (!container)
        {
            return placement;
        }

        auto it = std::ranges::find(container->children, id, &OutlineItem::id);
        placement.container = container->id;
        placement.item = *it;
        if (++it != container->children.end())
        {
            placement.before = it->id;
        }

        std::unordered_map<uint64_t, uint64_t> toOrdinal;
        for (size_t i = 0; i < subtree.size(); ++i)
        {
            toOrdinal.emplace(subtree[i], i + 1);
        }
        RemapEntities(placement.item, toOrdinal);
        return placement;
    }

    void RestoreOutlinePlacement(OutlineLayout& layout, const std::vector<uint64_t>& subtree, const OutlinePlacement& placement)
    {
        if (placement.item.id == OutlineRoot)
        {
            return;
        }

        std::unordered_map<uint64_t, uint64_t> fromOrdinal;
        for (size_t i = 0; i < subtree.size(); ++i)
        {
            fromOrdinal.emplace(i + 1, subtree[i]);
        }
        OutlineItem item = placement.item;
        RemapEntities(item, fromOrdinal);

        const uint64_t id = subtree.front();
        auto* current = FindOutlineContainer(layout.root, id);
        if (!current)
        {
            return;
        }
        std::erase_if(current->children, [id](const OutlineItem& child) { return child.id == id; });

        auto* target = FindOutlineItem(layout.root, placement.container);
        if (!target)
        {
            target = &layout.root;
        }
        const auto position = std::ranges::find(target->children, placement.before, &OutlineItem::id);
        target->children.insert(position, std::move(item));
    }

    static void FlattenItems(const std::vector<OutlineItem>& items,
                             const int32_t parent,
                             std::vector<ecs::SceneOutlineItem>& flat)
    {
        for (const auto& item : items)
        {
            const auto index = static_cast<int32_t>(flat.size());
            auto& entry = flat.emplace_back();
            entry.isFolder = IsOutlineFolder(item.id);
            entry.entity = entry.isFolder ? 0 : item.id;
            entry.folderName = item.folderName;
            entry.collapsed = item.collapsed;
            entry.parent = parent;
            FlattenItems(item.children, index, flat);
        }
    }

    void CollectOutlineEntities(const OutlineItem& item, std::vector<uint64_t>& entities)
    {
        if (item.id != OutlineRoot && !IsOutlineFolder(item.id))
        {
            entities.push_back(item.id);
        }
        for (const auto& child : item.children)
        {
            CollectOutlineEntities(child, entities);
        }
    }

    void RenumberOutline(OutlineItem& item, const std::unordered_map<uint64_t, uint64_t>& numbers)
    {
        if (const auto it = numbers.find(item.id); it != numbers.end())
        {
            item.id = it->second;
        }
        for (auto& child : item.children)
        {
            RenumberOutline(child, numbers);
        }
    }

    std::unordered_map<uint64_t, uint64_t> BuildRenumbering(const std::span<const ecs::Id> captured, const std::span<const ecs::Id> current)
    {
        std::unordered_map<uint64_t, uint64_t> numbers;
        for (size_t i = 0; i < captured.size() && i < current.size(); ++i)
        {
            if (captured[i].id != current[i].id)
            {
                numbers.emplace(captured[i].id, current[i].id);
            }
        }
        return numbers;
    }

    std::vector<ecs::SceneOutlineItem> FlattenOutline(const OutlineLayout& layout)
    {
        std::vector<ecs::SceneOutlineItem> flat;
        FlattenItems(layout.root.children, -1, flat);
        return flat;
    }

    static void BuildItems(const std::vector<ecs::SceneOutlineItem>& items,
                           const std::vector<std::vector<size_t>>& children,
                           const size_t slot,
                           OutlineItem& parent,
                           OutlineLayout& layout,
                           std::unordered_set<uint64_t>& used)
    {
        for (const size_t index : children[slot])
        {
            const auto& entry = items[index];
            OutlineItem item = {};
            if (entry.isFolder)
            {
                item.id = OutlineFolderBit | layout.nextFolder++;
                item.folderName = entry.folderName;
            }
            else
            {
                if (entry.entity == OutlineRoot || !used.insert(entry.entity).second)
                {
                    continue;
                }
                item.id = entry.entity;
            }

            item.collapsed = entry.collapsed;
            BuildItems(items, children, index + 1, item, layout, used);
            parent.children.push_back(std::move(item));
        }
    }

    OutlineLayout BuildOutline(const std::vector<ecs::SceneOutlineItem>& items)
    {
        std::vector<std::vector<size_t>> children(items.size() + 1);
        for (size_t i = 0; i < items.size(); ++i)
        {
            const int32_t parent = items[i].parent;
            if (parent >= -1 && parent < static_cast<int32_t>(i))
            {
                children[parent + 1].push_back(i);
            }
        }

        OutlineLayout layout = {};
        std::unordered_set<uint64_t> used;
        BuildItems(items, children, 0, layout.root, layout, used);
        return layout;
    }
}
