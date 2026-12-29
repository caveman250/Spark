#include "AssetOutlineWindow.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "platform/IWindow.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/render/MaterialInstance.h"
#include "engine/input/InputComponent.h"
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
        EndDrag();
        m_ReorderRows.clear();
        m_ReorderLists.clear();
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
        UpdateDrag();
        if (!m_PendingRoot || !treeView)
        {
            return;
        }

        if (m_RootNode != ecs::InvalidEntity)
        {
            world->DestroyEntity(m_RootNode);
        }

        EndDrag();
        m_ReorderRows.clear();
        m_ReorderLists.clear();
        AddNode(*m_PendingRoot, m_TreeView);
        m_PendingRoot.reset();
        treeView->dirty = true;
    }

    ecs::Id AssetOutlineWindow::AddNode(const AssetOutlineItem& item, const ecs::Id& parent)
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
            node.treeNode->onSelected.Subscribe([this, onSelected = item.onSelected]()
            {
                if (!m_Dragging)
                {
                    onSelected();
                }
            });
        }
        if (parent == m_TreeView)
        {
            m_RootNode = node.entity;
        }

        if (!item.onChildMoved)
        {
            for (const auto& child : item.children)
            {
                AddNode(child, node.entity);
            }
            return node.entity;
        }

        const size_t list = m_ReorderLists.size();
        m_ReorderLists.push_back(item.onChildMoved);
        m_ReorderRows.push_back({ .node = node.entity, .list = list });
        for (size_t i = 0; i < item.children.size(); ++i)
        {
            m_ReorderRows.push_back({ .node = AddNode(item.children[i], node.entity), .list = list, .index = i });
        }
        return node.entity;
    }

    void AssetOutlineWindow::UpdateDrag()
    {
        auto world = Application::Get()->GetWorld();
        const auto* input = world->GetSingletonComponent<input::InputComponent>();
        const bool mouseDown = input->mouseButtonStates[static_cast<int>(input::MouseButton::Left)] == input::KeyState::Down;
        const math::IntVec2 mousePos = { input->mouseX, input->mouseY };

        if (!m_DragRow)
        {
            if (!mouseDown)
            {
                return;
            }

            for (const auto& row : m_ReorderRows)
            {
                const auto* mouse = world->GetComponent<se::ui::components::MouseInputComponent>(row.node);
                if (!row.index || !mouse)
                {
                    continue;
                }
                for (const auto& event : mouse->mouseEvents)
                {
                    if (event.button == input::MouseButton::Left && event.state == input::KeyState::Down)
                    {
                        m_DragRow = row;
                        m_DragStart = mousePos;
                        return;
                    }
                }
            }
            return;
        }

        if (!m_Dragging)
        {
            const float threshold = 4.f * Application::Get()->GetWindow()->GetContentScale();
            m_Dragging = mouseDown &&
                (std::abs(mousePos.x - m_DragStart.x) > threshold || std::abs(mousePos.y - m_DragStart.y) > threshold);
        }

        if (mouseDown)
        {
            if (m_Dragging)
            {
                ShowDropIndicator(FindDropTarget(m_DragRow->list, mousePos));
            }
            return;
        }

        if (m_Dragging)
        {
            if (const auto target = FindDropTarget(m_DragRow->list, mousePos))
            {
                m_ReorderLists[m_DragRow->list](*m_DragRow->index, target->index);
            }
        }
        EndDrag();
    }

    std::optional<AssetOutlineWindow::DropTarget> AssetOutlineWindow::FindDropTarget(const size_t list, const math::IntVec2& mousePos) const
    {
        auto world = Application::Get()->GetWorld();
        for (const auto& row : m_ReorderRows)
        {
            const auto* transform = world->GetComponent<se::ui::components::RectTransformComponent>(row.node);
            if (row.list != list || !transform || !transform->rect.Contains(mousePos))
            {
                continue;
            }

            const auto& rect = transform->rect;
            const bool below = !row.index || mousePos.y >= rect.topLeft.y + rect.size.y / 2;
            return DropTarget{
                .index = row.index ? *row.index + (below ? 1 : 0) : 0,
                .position = { rect.topLeft.x, below ? rect.topLeft.y + rect.size.y : rect.topLeft.y },
                .width = rect.size.x
            };
        }
        return std::nullopt;
    }

    void AssetOutlineWindow::ShowDropIndicator(const std::optional<DropTarget>& target)
    {
        auto world = Application::Get()->GetWorld();
        if (!target)
        {
            if (m_DropIndicator != ecs::InvalidEntity)
            {
                world->DestroyEntity(m_DropIndicator);
                m_DropIndicator = ecs::InvalidEntity;
            }
            return;
        }

        se::ui::components::RectTransformComponent* transform = nullptr;
        if (m_DropIndicator == ecs::InvalidEntity)
        {
            m_DropIndicator = world->CreateEntity(m_Editor->GetEditorScene(), "Asset Outline Drop Indicator");
            world->AddComponent<se::ui::components::WidgetComponent>(m_DropIndicator);
            auto* image = world->AddComponent<se::ui::components::ImageComponent>(m_DropIndicator);
            image->materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_scroll_bar.sass");
            transform = world->AddComponent<se::ui::components::RectTransformComponent>(m_DropIndicator);
            transform->anchors = { 0.f, 0.f, 0.f, 0.f };
            transform->layer = -1;
        }
        else
        {
            transform = world->GetComponent<se::ui::components::RectTransformComponent>(m_DropIndicator);
        }

        const float reciprocal = 1.f / Application::Get()->GetWindow()->GetContentScale();
        transform->minX = static_cast<float>(target->position.x) * reciprocal;
        transform->maxX = static_cast<float>(target->position.x + target->width) * reciprocal;
        transform->minY = static_cast<float>(target->position.y) * reciprocal - 1.f;
        transform->maxY = static_cast<float>(target->position.y) * reciprocal + 1.f;
    }

    void AssetOutlineWindow::EndDrag()
    {
        ShowDropIndicator(std::nullopt);
        m_DragRow.reset();
        m_Dragging = false;
    }
}
