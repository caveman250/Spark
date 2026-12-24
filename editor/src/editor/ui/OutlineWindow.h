#pragma once

#include "ToolWindow.h"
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
    struct CreateEntityState
    {
        ecs::Id entity;
    };

    class OutlineWindow : public ToolWindow
    {
    public:
        OutlineWindow(Editor* editor) : ToolWindow(editor) {}
        void ConstructUI() override;
        void DestroyUI() override;
        void RebuildOutline();
        void Update() override;

        ecs::Id GetWindow() const { return m_Window; }

    private:
        struct OutlineNode
        {
            ecs::Id node;
            ecs::Id textEntity;
            ecs::Id parent;
            std::string name;
            bool isPrefabReference = false;
        };

        void CollectEntries(ecs::World* world, const ecs::Id& entity, const ecs::Id& parent, std::vector<std::pair<ecs::Id, OutlineNode>>& entries) const;
        void AddEntityUI(ecs::World* world, const ecs::Id& entity, OutlineNode entry, se::ui::components::RectTransformComponent* treeView);

        ecs::Id m_Window;
        ecs::Id m_TreeViewEntity;
        std::unordered_map<ecs::Id, OutlineNode> m_Nodes = {};
        bool m_Valid = false;
    };
}
