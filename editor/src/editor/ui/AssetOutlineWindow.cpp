#include "AssetOutlineWindow.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/TreeNodeComponent.h"
#include "engine/ui/components/TreeViewComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/TreeViewUtil.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui
{
    void AssetOutlineWindow::ConstructUI()
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        se::ui::components::RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComp;
        se::ui::components::TitleBarComponent* titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        m_Window = se::ui::util::CreateWindow(&windowTransform,
                                              &windowComp,
                                              &titleBarComp,
                                              contentArea,
                                              titleArea,
                                              "Outline",
                                              scene,
                                              m_OnClose);
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };

        auto scrollBox = se::ui::util::CreateScrollBox(scene);
        world->AddChild(contentArea, scrollBox.scrollBoxEntity);

        se::ui::components::RectTransformComponent* treeRect = nullptr;
        se::ui::components::TreeViewComponent* treeView = nullptr;
        m_TreeView = se::ui::util::CreateTreeView(&treeView, &treeRect, scene);
        treeRect->anchors = { 0.f, 1.f, 0.f, 0.f };
        treeRect->minX = 5;
        treeRect->maxX = 15;
        treeRect->maxY = 5;
        world->AddChild(scrollBox.scrollViewEntity, m_TreeView);
    }

    void AssetOutlineWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
        m_RootNode = ecs::InvalidEntity;
        m_Root.reset();
    }

    static bool HasSameNames(const AssetOutlineItem& a, const AssetOutlineItem& b)
    {
        return a.name == b.name && a.key == b.key && std::ranges::equal(a.children, b.children, HasSameNames);
    }

    void AssetOutlineWindow::SetRoot(const AssetOutlineItem& root)
    {
        if (m_Root && HasSameNames(*m_Root, root))
        {
            return;
        }
        m_Root = root;
        m_PendingRoot = root;
    }

    void AssetOutlineWindow::Update()
    {
        auto world = Application::Get()->GetWorld();
        auto* treeView = world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeView);
        if (!m_PendingRoot || !treeView)
        {
            return;
        }

        if (m_RootNode != ecs::InvalidEntity)
        {
            world->DestroyEntity(m_RootNode);
        }

        AddNode(*m_PendingRoot, m_TreeView);
        m_PendingRoot.reset();
        treeView->dirty = true;
    }

    void AssetOutlineWindow::AddNode(const AssetOutlineItem& item, const ecs::Id& parent)
    {
        auto world = Application::Get()->GetWorld();
        const se::ui::util::TreeNodeParams params = {
            .treeViewEntity = m_TreeView,
            .parentNode = parent,
            .name = item.name,
            .scene = m_Editor->GetEditorScene(),
            .treeViewRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_TreeView),
            .contextOptions = item.contextOptions
        };
        const auto node = se::ui::util::InsertTreeNode(params);
        node.text->text = item.name;
        node.treeNode->selectable = item.selectable;
        if (item.onSelected)
        {
            node.treeNode->onSelected.Subscribe([onSelected = item.onSelected]() { onSelected(); });
        }
        if (parent == m_TreeView)
        {
            m_RootNode = node.entity;
        }

        for (const auto& child : item.children)
        {
            AddNode(child, node.entity);
        }
    }
}
