#pragma once

#include "ToolWindow.h"
#include "spark.h"
#include "engine/math/math.h"

namespace se::editor::ui
{
    struct AssetOutlineItem
    {
        std::string name;
        std::string icon = {};
        std::vector<AssetOutlineItem> children = {};
        std::function<void()> onSelected = {};
        std::vector<std::pair<std::string, std::function<void()>>> contextOptions = {};
        std::string key = {};
        bool selectable = true;
        std::function<void(size_t, size_t)> onChildMoved = {};
    };

    class AssetOutlineWindow : public ToolWindow
    {
    public:
        AssetOutlineWindow(Editor* editor, std::function<void()> onClose)
            : ToolWindow(editor)
            , m_OnClose(std::move(onClose))
        {}

        void Update() override;
        void ConstructUI() override;
        void DestroyUI() override;

        void SetRoot(const AssetOutlineItem& root);
        const ecs::Id& GetWindow() const { return m_Window; }

    private:
        struct ReorderRow
        {
            ecs::Id node = {};
            size_t list = 0;
            std::optional<size_t> index = {};
        };

        struct DropTarget
        {
            size_t index = 0;
            math::IntVec2 position = {};
            int width = 0;
        };

        ecs::Id AddNode(const AssetOutlineItem& item, const ecs::Id& parent);
        void UpdateDrag();
        std::optional<DropTarget> FindDropTarget(size_t list, const math::IntVec2& mousePos) const;
        void ShowDropIndicator(const std::optional<DropTarget>& target);
        void EndDrag();

        std::function<void()> m_OnClose = {};
        std::optional<AssetOutlineItem> m_PendingRoot = {};
        std::optional<AssetOutlineItem> m_Root = {};
        ecs::Id m_Window = {};
        ecs::Id m_TreeView = {};
        ecs::Id m_RootNode = ecs::InvalidEntity;
        std::vector<ReorderRow> m_ReorderRows = {};
        std::vector<std::function<void(size_t, size_t)>> m_ReorderLists = {};
        std::optional<ReorderRow> m_DragRow = {};
        math::IntVec2 m_DragStart = {};
        bool m_Dragging = false;
        ecs::Id m_DropIndicator = ecs::InvalidEntity;
    };
}
