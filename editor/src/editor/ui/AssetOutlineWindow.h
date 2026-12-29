#pragma once

#include "ToolWindow.h"
#include "spark.h"

namespace se::editor::ui
{
    struct AssetOutlineItem
    {
        std::string name;
        std::vector<AssetOutlineItem> children = {};
        std::function<void()> onSelected = {};
        std::vector<std::pair<std::string, std::function<void()>>> contextOptions = {};
        std::string key = {};
        bool selectable = true;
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
        void AddNode(const AssetOutlineItem& item, const ecs::Id& parent);

        std::function<void()> m_OnClose = {};
        std::optional<AssetOutlineItem> m_PendingRoot = {};
        std::optional<AssetOutlineItem> m_Root = {};
        ecs::Id m_Window = {};
        ecs::Id m_TreeView = {};
        ecs::Id m_RootNode = ecs::InvalidEntity;
    };
}
