#pragma once

#include <optional>

#include "OutlineLayout.h"
#include "ToolWindow.h"
#include "editor/ui/util/SearchFieldUtil.h"
#include "engine/math/math.h"
#include "engine/ecs/SceneOutlineItem.h"
#include "engine/ui/Rect.h"

namespace se::ecs
{
    class World;
}
namespace se::ui::components
{
    struct TreeViewComponent;
    struct RectTransformComponent;
}

namespace se::editor::ui
{
    class OutlineWindow : public ToolWindow
    {
    public:
        OutlineWindow(Editor* editor) : ToolWindow(editor) {}
        void ConstructUI() override;
        void DestroyUI() override;
        void RebuildOutline();
        void Update() override;

        void StoreSceneLayout();
        std::vector<ecs::SceneOutlineItem> GetPrefabOutline();
        void ResetPrefabLayout();
        void SortByOutline(std::vector<ecs::Id>& entities);
        std::vector<OutlinePlacement> CapturePlacements(const std::vector<ecs::Id>& entities);
        void RestorePlacement(const ecs::Id& entity, const OutlinePlacement& placement);

        ecs::Id GetWindow() const { return m_Window; }
        size_t GetItemCount() const { return m_Nodes.size(); }

    private:
        struct OutlineNode
        {
            ecs::Id node = {};
            ecs::Id textEntity = {};
            ecs::Id countEntity = {};
            uint64_t container = OutlineRoot;
            std::string name;
            bool isPrefabReference = false;
        };

        struct OutlineDocument
        {
            ecs::Id id = ecs::InvalidEntity;
            OutlineLayout layout = {};
        };

        struct DropTarget
        {
            uint64_t container = OutlineRoot;
            uint64_t before = OutlineRoot;
            se::ui::Rect indicator = {};
        };

        bool IsPrefabMode() const;
        bool CanEditLayout() const;
        OutlineDocument& GetDocument();
        std::vector<OutlineEntity> CollectEntities() const;
        void CollectEntity(ecs::World* world, const ecs::Id& entity, const ecs::Id& parent, std::vector<OutlineEntity>& entities) const;
        void LoadDocument();
        std::vector<ecs::Id> GetPrefabSubtree() const;
        void ReadCollapsedState();

        void DestroyNodes(ecs::World* world, const std::unordered_map<uint64_t, OutlineNode>& kept);
        void AddNodeUI(uint64_t id, OutlineNode node, bool collapsed, se::ui::components::RectTransformComponent* treeView);
        ecs::Id AddFolderCount(const ecs::Id& node) const;
        void UpdateFilter();
        void ApplyFilter();
        bool FilterItem(ecs::World* world, const OutlineItem& item, const std::string& filter);
        bool OrderNodes(ecs::World* world, const OutlineItem& container);
        void SubscribeRename(uint64_t id, se::ui::components::EditableTextComponent* text);
        void BeginRename(uint64_t id);
        void SelectNode(uint64_t id);
        std::vector<uint64_t> GetEntityOrder();
        std::vector<uint64_t> GetDraggedIds();
        void EndRename(uint64_t id, const std::string& name);

        void EditLayout(const std::function<void(OutlineLayout&)>& edit);
        void SetLayout(const ecs::Id& document, const OutlineLayout& layout);

        void UpdateDrag();
        std::optional<DropTarget> FindDropTarget(const math::IntVec2& mousePos);
        void ShowDropIndicator(const std::optional<DropTarget>& target);
        void EndDrag();

        ecs::Id m_Window;
        ecs::Id m_TreeViewEntity;
        ecs::Id m_ScrollViewEntity;
        std::unordered_map<uint64_t, OutlineNode> m_Nodes = {};
        OutlineDocument m_SceneDocument = {};
        OutlineDocument m_PrefabDocument = {};
        std::vector<std::pair<ecs::Id, OutlinePlacement>> m_PendingPlacements = {};
        util::SearchField m_FilterField = {};
        std::string m_Filter = {};
        bool m_ShowingPrefab = false;
        bool m_NeedsRebuild = false;
        bool m_Valid = false;

        uint64_t m_DragId = OutlineRoot;
        uint64_t m_SelectionAnchor = OutlineRoot;
        math::IntVec2 m_DragStart = {};
        bool m_Dragging = false;
        ecs::Id m_DropIndicator = ecs::InvalidEntity;
    };
}
