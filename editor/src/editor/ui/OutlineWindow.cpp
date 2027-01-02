#include "OutlineWindow.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/input/InputComponent.h"
#include "engine/input/InputUtil.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/TreeNodeComponent.h"
#include "engine/ui/components/TreeViewComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/TreeViewUtil.h"
#include "engine/ui/util/WindowUtil.h"
#include "editor/Transactions.h"
#include "editor/ui/Style.h"
#include "editor/ui/util/OutlineLayoutUtil.h"
#include "editor/ui/util/ReparentUtil.h"
#include "engine/render/MaterialInstance.h"
#include "engine/string/util/StringUtil.h"

namespace se::editor::ui
{
    static constexpr float FilterMargin = 6.f;
    static constexpr float FilterHeight = 22.f;
    static constexpr float FolderCountWidth = 40.f;

    static void AppendEntityOrder(const OutlineItem& item, std::vector<uint64_t>& order)
    {
        for (const auto& child : item.children)
        {
            if (!util::IsOutlineFolder(child.id))
            {
                order.push_back(child.id);
            }
            AppendEntityOrder(child, order);
        }
    }

    void OutlineWindow::ConstructUI()
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        se::ui::components::RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComp;
        se::ui::components::TitleBarComponent* titleBarComp;
        ecs::Id childArea;
        ecs::Id titleArea;
        m_Window = ::se::ui::util::CreateWindow(&windowTransform,
            &windowComp,
            &titleBarComp,
            childArea,
            titleArea,
            "Outline",
            editor->GetEditorScene());
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };
        windowTransform->minX = 20;
        windowTransform->maxX = 300;
        windowTransform->minY = 20;
        windowTransform->maxY = 380;

        m_Filter = {};
        m_FilterField = util::CreateSearchField(childArea, "Filter entities");
        auto* filterRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_FilterField.background);
        filterRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        filterRect->minX = filterRect->maxX = FilterMargin;
        filterRect->minY = FilterMargin;
        filterRect->maxY = FilterMargin + FilterHeight;

        auto scrollBox = ::se::ui::util::CreateScrollBox(editor->GetEditorScene());
        scrollBox.transform->minY = FilterMargin * 2.f + FilterHeight;
        world->AddChild(childArea, scrollBox.scrollBoxEntity);

        se::ui::components::RectTransformComponent* transformComp = nullptr;
        se::ui::components::TreeViewComponent* treeViewComp = nullptr;
        m_TreeViewEntity = ::se::ui::util::CreateTreeView(&treeViewComp, &transformComp, editor->GetEditorScene());
        world->AddChild(scrollBox.scrollViewEntity, m_TreeViewEntity);
        treeViewComp->selectionContextOptions = {
            std::make_pair("Delete Selected", [editor]() { editor->Delete(); })
        };
        m_ScrollViewEntity = scrollBox.scrollViewEntity;
        transformComp->anchors = { 0.f, 1.f, 0.f, 0.f };
        transformComp->maxY = 5;

        m_Nodes.clear();
        m_Valid = true;

        RebuildOutline();
    }

    void OutlineWindow::DestroyUI()
    {
        m_Valid = false;
    }

    bool OutlineWindow::IsPrefabMode() const
    {
        return m_Editor->GetModeManager().IsEditingPrefab();
    }

    bool OutlineWindow::CanEditLayout() const
    {
        return !m_Editor->InGameMode();
    }

    OutlineWindow::OutlineDocument& OutlineWindow::GetDocument()
    {
        return IsPrefabMode() ? m_PrefabDocument : m_SceneDocument;
    }

    void OutlineWindow::RebuildOutline()
    {
        if (!m_Valid)
        {
            return;
        }

        SPARK_PROFILE_FUNCTION();
        auto world = Application::Get()->GetWorld();
        m_NeedsRebuild = false;

        SPARK_PROFILE_BEGIN_BLOCK("Outline::CollectEntries");
        const std::vector<OutlineEntity> entities = CollectEntities();

        const ecs::Id documentId = IsPrefabMode() ? m_Editor->GetModeManager().GetMode().GetRootEntity() : m_Editor->GetLoadedScene();
        OutlineDocument& document = GetDocument();
        const bool newDocument = document.id != documentId;
        if (newDocument || m_ShowingPrefab != IsPrefabMode())
        {
            EndDrag();
            DestroyNodes(world, {});
            m_ShowingPrefab = IsPrefabMode();
            m_Filter = {};
            util::ClearSearchField(m_FilterField);
            ApplyFilter();
        }

        ReadCollapsedState();
        if (newDocument)
        {
            document.id = documentId;
            LoadDocument();
        }
        util::SyncOutline(document.layout, entities);

        for (const auto& [entity, placement] : m_PendingPlacements)
        {
            std::vector<ecs::Id> subtree = { entity };
            world->GetChildrenRecursive(subtree, entity);
            util::RestoreOutlinePlacement(document.layout, { subtree.begin(), subtree.end() }, placement);
            util::SyncOutline(document.layout, entities);
        }
        m_PendingPlacements.clear();
        SPARK_PROFILE_END_BLOCK

        std::unordered_map<uint64_t, const OutlineEntity*> entitiesById;
        for (const auto& entity : entities)
        {
            entitiesById.emplace(entity.id, &entity);
        }

        std::vector<std::pair<const OutlineItem*, OutlineNode>> entries;
        const std::function<void(const OutlineItem&)> flatten = [&](const OutlineItem& container)
        {
            for (const auto& item : container.children)
            {
                OutlineNode node = { .container = container.id };
                if (util::IsOutlineFolder(item.id))
                {
                    node.name = item.folderName;
                }
                else
                {
                    const OutlineEntity* entity = entitiesById.at(item.id);
                    node.name = entity->name;
                    node.isPrefabReference = entity->isPrefabReference;
                }
                entries.emplace_back(&item, std::move(node));
                flatten(item);
            }
        };
        flatten(document.layout.root);

        SPARK_PROFILE_BEGIN_BLOCK("Outline::DestroyNodes");
        std::unordered_map<uint64_t, OutlineNode> keptNodes;
        for (const auto& [item, entry] : entries)
        {
            const auto it = m_Nodes.find(item->id);
            if (it != m_Nodes.end() &&
                it->second.container == entry.container &&
                it->second.isPrefabReference == entry.isPrefabReference &&
                (entry.container == OutlineRoot || keptNodes.contains(entry.container)))
            {
                keptNodes.emplace(item->id, it->second);
            }
        }
        DestroyNodes(world, keptNodes);
        SPARK_PROFILE_END_BLOCK

        SPARK_PROFILE_BEGIN_BLOCK("Outline::CreateNodes");
        auto treeViewRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_TreeViewEntity);
        for (auto& [item, entry] : entries)
        {
            const auto it = m_Nodes.find(item->id);
            if (it == m_Nodes.end())
            {
                AddNodeUI(item->id, std::move(entry), item->collapsed, treeViewRect);
            }
            else if (it->second.name != entry.name)
            {
                world->GetComponent<se::ui::components::EditableTextComponent>(it->second.textEntity)->text = entry.name;
                it->second.name = entry.name;
            }

            if (util::IsOutlineFolder(item->id))
            {
                world->GetComponent<se::ui::components::TextComponent>(m_Nodes.at(item->id).countEntity)->text = std::to_string(item->children.size());
            }
        }

        if (OrderNodes(world, document.layout.root))
        {
            world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeViewEntity)->dirty = true;
            treeViewRect->needsLayout = true;
        }

        if (!m_Filter.empty())
        {
            ApplyFilter();
        }
    }

    void OutlineWindow::UpdateFilter()
    {
        const std::string filter = string::util::ToLower(util::UpdateSearchField(m_FilterField));
        if (filter != m_Filter)
        {
            m_Filter = filter;
            ApplyFilter();
        }
    }

    void OutlineWindow::ApplyFilter()
    {
        auto* world = Application::Get()->GetWorld();
        for (const auto& item : GetDocument().layout.root.children)
        {
            FilterItem(world, item, m_Filter);
        }

        auto* treeView = world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeViewEntity);
        treeView->filtering = !m_Filter.empty();
        treeView->dirty = true;
        world->GetComponent<se::ui::components::RectTransformComponent>(m_TreeViewEntity)->needsLayout = true;
    }

    bool OutlineWindow::FilterItem(ecs::World* world, const OutlineItem& item, const std::string& filter)
    {
        const auto it = m_Nodes.find(item.id);
        if (it == m_Nodes.end())
        {
            return false;
        }

        bool visible = string::util::ToLower(it->second.name).contains(filter);
        for (const auto& child : item.children)
        {
            visible |= FilterItem(world, child, filter);
        }
        world->GetComponent<se::ui::components::TreeNodeComponent>(it->second.node)->filteredOut = !visible;
        return visible;
    }

    void OutlineWindow::DestroyNodes(ecs::World* world, const std::unordered_map<uint64_t, OutlineNode>& kept)
    {
        bool removedNodes = false;
        for (const auto& [id, node] : m_Nodes)
        {
            if (!kept.contains(id))
            {
                world->DestroyEntity(node.node);
                removedNodes = true;
            }
        }
        m_Nodes = kept;

        if (removedNodes)
        {
            world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeViewEntity)->dirty = true;
            world->GetComponent<se::ui::components::RectTransformComponent>(m_TreeViewEntity)->needsLayout = true;
        }
    }

    bool OutlineWindow::OrderNodes(ecs::World* world, const OutlineItem& container)
    {
        bool reordered = false;
        if (container.children.size() > 1)
        {
            const ecs::Id parentNode = container.id == OutlineRoot ? m_TreeViewEntity : m_Nodes.at(container.id).node;
            std::vector<ecs::Id> desired;
            std::unordered_set<ecs::Id> desiredSet;
            for (const auto& item : container.children)
            {
                desired.push_back(m_Nodes.at(item.id).node);
                desiredSet.insert(desired.back());
            }

            std::vector<ecs::Id> current;
            for (const auto& child : world->GetChildren(parentNode))
            {
                if (desiredSet.contains(child))
                {
                    current.push_back(child);
                }
            }

            if (current != desired)
            {
                for (const auto& node : desired)
                {
                    world->RemoveChild(parentNode, node);
                    world->AddChild(parentNode, node);
                }
                reordered = true;
            }
        }

        for (const auto& item : container.children)
        {
            reordered |= OrderNodes(world, item);
        }
        return reordered;
    }

    std::vector<OutlineEntity> OutlineWindow::CollectEntities() const
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = IsPrefabMode() ? m_Editor->GetModeManager().GetAssetScene() : m_Editor->GetLoadedScene();

        std::vector<OutlineEntity> entities;
        if (scene == ecs::InvalidEntity)
        {
            return entities;
        }

        for (const auto& entity : world->GetSceneEntities(scene))
        {
            if (world->GetParent(entity) == ecs::InvalidEntity)
            {
                CollectEntity(world, entity, ecs::InvalidEntity, entities);
            }
        }
        return entities;
    }

    void OutlineWindow::CollectEntity(ecs::World* world, const ecs::Id& entity, const ecs::Id& parent, std::vector<OutlineEntity>& entities) const
    {
        const bool isPrefabReference = bits::GetFlag(*entity.flags, ecs::IdFlags::PrefabEntity) && !IsPrefabMode();
        entities.push_back({ .id = entity.id, .parent = parent.id, .name = *entity.name, .isPrefabReference = isPrefabReference });

        if (isPrefabReference)
        {
            return;
        }

        for (const auto& child : world->GetChildren(entity))
        {
            CollectEntity(world, child, entity, entities);
        }
    }

    std::vector<ecs::Id> OutlineWindow::GetPrefabSubtree() const
    {
        std::vector<ecs::Id> subtree = { m_Editor->GetModeManager().GetMode().GetRootEntity() };
        Application::Get()->GetWorld()->GetChildrenRecursive(subtree, m_Editor->GetModeManager().GetMode().GetRootEntity());
        return subtree;
    }

    void OutlineWindow::LoadDocument()
    {
        OutlineDocument& document = GetDocument();
        if (document.id == ecs::InvalidEntity)
        {
            document.layout = {};
            return;
        }

        if (!IsPrefabMode())
        {
            document.layout = util::BuildOutline(Application::Get()->GetWorld()->GetSceneOutline(document.id));
            return;
        }

        const auto prefab = std::static_pointer_cast<ecs::Prefab>(m_Editor->GetModeManager().GetMode().GetEditingAsset());
        const std::vector<ecs::Id> subtree = GetPrefabSubtree();
        std::vector<ecs::SceneOutlineItem> items = prefab->m_Outline;
        for (auto& item : items)
        {
            if (!item.isFolder)
            {
                item.entity = item.entity < subtree.size() ? subtree[item.entity].id : ecs::InvalidEntity;
            }
        }
        document.layout = util::BuildOutline(items);
    }

    void OutlineWindow::ReadCollapsedState()
    {
        auto world = Application::Get()->GetWorld();
        OutlineItem& root = GetDocument().layout.root;
        const std::function<void(OutlineItem&)> read = [&](OutlineItem& item)
        {
            if (const auto it = m_Nodes.find(item.id); it != m_Nodes.end())
            {
                item.collapsed = world->GetComponent<se::ui::components::TreeNodeComponent>(it->second.node)->collapsed;
            }

            for (auto& child : item.children)
            {
                read(child);
            }
        };
        read(root);
    }

    void OutlineWindow::StoreSceneLayout()
    {
        if (!m_Valid || m_Editor->GetLoadedScene() == ecs::InvalidEntity)
        {
            return;
        }

        if (!IsPrefabMode())
        {
            RebuildOutline();
        }

        if (m_SceneDocument.id == m_Editor->GetLoadedScene())
        {
            Application::Get()->GetWorld()->SetSceneOutline(m_SceneDocument.id, util::FlattenOutline(m_SceneDocument.layout));
        }
    }

    std::vector<ecs::SceneOutlineItem> OutlineWindow::GetPrefabOutline()
    {
        RebuildOutline();

        std::unordered_map<uint64_t, uint64_t> ordinals;
        const std::vector<ecs::Id> subtree = GetPrefabSubtree();
        for (size_t i = 0; i < subtree.size(); ++i)
        {
            ordinals.emplace(subtree[i].id, i);
        }

        std::vector<ecs::SceneOutlineItem> items = util::FlattenOutline(m_PrefabDocument.layout);
        for (auto& item : items)
        {
            if (!item.isFolder)
            {
                const auto ordinal = ordinals.find(item.entity);
                item.entity = ordinal != ordinals.end() ? ordinal->second : subtree.size();
            }
        }
        return items;
    }

    void OutlineWindow::ResetPrefabLayout()
    {
        m_PrefabDocument = {};
    }

    std::vector<uint64_t> OutlineWindow::GetEntityOrder()
    {
        std::vector<uint64_t> order;
        AppendEntityOrder(GetDocument().layout.root, order);
        return order;
    }

    void OutlineWindow::SortByOutline(std::vector<ecs::Id>& entities)
    {
        const std::vector<uint64_t> order = GetEntityOrder();
        std::ranges::stable_sort(entities, {}, [&order](const ecs::Id& entity)
        {
            return std::ranges::find(order, entity.id) - order.begin();
        });
    }

    std::vector<OutlinePlacement> OutlineWindow::CapturePlacements(const std::vector<ecs::Id>& entities)
    {
        ReadCollapsedState();
        OutlineLayout layout = GetDocument().layout;
        std::vector<OutlinePlacement> placements(entities.size());
        for (size_t i = entities.size(); i-- > 0;)
        {
            std::vector<ecs::Id> subtree = { entities[i] };
            Application::Get()->GetWorld()->GetChildrenRecursive(subtree, entities[i]);
            placements[i] = util::CaptureOutlinePlacement(layout, { subtree.begin(), subtree.end() });
            if (auto* container = util::FindOutlineContainer(layout.root, entities[i].id))
            {
                std::erase_if(container->children, [&](const OutlineItem& child) { return child.id == entities[i].id; });
            }
        }
        return placements;
    }

    void OutlineWindow::RestorePlacement(const ecs::Id& entity, const OutlinePlacement& placement)
    {
        m_PendingPlacements.emplace_back(entity, placement);
    }

    void OutlineWindow::EditLayout(const std::function<void(OutlineLayout&)>& edit)
    {
        if (!CanEditLayout())
        {
            return;
        }

        ReadCollapsedState();
        const OutlineDocument& document = GetDocument();
        const OutlineLayout before = document.layout;
        OutlineLayout after = before;
        edit(after);
        if (after.root == before.root)
        {
            return;
        }

        std::vector<uint64_t> numbers;
        util::CollectOutlineEntities(before.root, numbers);
        util::CollectOutlineEntities(after.root, numbers);
        const TransactionEntities captured(numbers.begin(), numbers.end());

        auto* world = Application::Get()->GetWorld();
        const auto capturedIndex = [&captured](const ecs::Id& entity) -> std::optional<size_t>
        {
            if (entity == ecs::InvalidEntity)
            {
                return std::nullopt;
            }
            return std::ranges::find(captured, entity) - captured.begin();
        };
        std::vector<std::pair<ecs::Id, ecs::Id>> changes;
        util::CollectParentChanges(world, after.root, OutlineRoot, changes);
        std::vector<util::Reparent> reparents;
        for (const auto& [entity, parent] : changes)
        {
            const ecs::Id oldParent = world->GetParent(entity);
            size_t childIndex = 0;
            if (oldParent != ecs::InvalidEntity)
            {
                const auto& siblings = world->GetChildren(oldParent);
                childIndex = std::ranges::find(siblings, entity) - siblings.begin();
            }
            reparents.push_back({
                .entity = *capturedIndex(entity),
                .oldParent = capturedIndex(oldParent),
                .newParent = capturedIndex(parent),
                .childIndex = childIndex,
                .transforms = util::BuildReparentedTransforms(world, entity, parent)
            });
        }
        std::ranges::stable_sort(reparents, {}, &util::Reparent::childIndex);

        const ecs::Id documentId = document.id;
        const auto set = [this, documentId, captured](OutlineLayout layout, const TransactionEntities& entities)
        {
            util::RenumberOutline(layout.root, util::BuildRenumbering(captured, entities));
            SetLayout(documentId, layout);
        };
        Transactions::Get()->PushEntityAction(captured,
            [set, after, reparents](TransactionEntities& entities)
            {
                util::ApplyReparents(reparents, entities, false);
                set(after, entities);
            },
            [set, before, reparents](TransactionEntities& entities)
            {
                util::ApplyReparents(reparents, entities, true);
                set(before, entities);
            });
    }

    void OutlineWindow::SetLayout(const ecs::Id& document, const OutlineLayout& layout)
    {
        if (GetDocument().id != document)
        {
            return;
        }

        ReadCollapsedState();
        GetDocument().layout = layout;
        m_NeedsRebuild = true;
    }

    void OutlineWindow::UpdateDrag()
    {
        auto world = Application::Get()->GetWorld();
        const auto inputComp = world->GetSingletonComponent<input::InputComponent>();
        const bool mouseDown = inputComp->mouseButtonStates[static_cast<int>(input::MouseButton::Left)] == input::KeyState::Down;
        const math::IntVec2 mousePos = { inputComp->mouseX, inputComp->mouseY };

        if (m_DragId == OutlineRoot)
        {
            if (!mouseDown || !CanEditLayout())
            {
                return;
            }

            for (const auto& [id, node] : m_Nodes)
            {
                for (const auto& event : world->GetComponent<se::ui::components::MouseInputComponent>(node.node)->mouseEvents)
                {
                    if (event.button == input::MouseButton::Left && event.state == input::KeyState::Down)
                    {
                        m_DragId = id;
                        m_DragStart = mousePos;
                        return;
                    }
                }
            }
            return;
        }

        if (!m_Nodes.contains(m_DragId))
        {
            EndDrag();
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
                ShowDropIndicator(FindDropTarget(mousePos));
            }
            return;
        }

        if (m_Dragging)
        {
            if (const auto target = FindDropTarget(mousePos))
            {
                EditLayout([ids = GetDraggedIds(), target](OutlineLayout& layout)
                {
                    for (const uint64_t id : ids)
                    {
                        util::MoveOutlineItem(layout, id, target->container, target->before);
                    }
                });
            }
        }
        EndDrag();
    }

    std::vector<uint64_t> OutlineWindow::GetDraggedIds()
    {
        const std::vector<ecs::Id>& selected = m_Editor->GetSelectedEntities();
        if (selected.size() < 2 || !std::ranges::contains(selected, ecs::Id(m_DragId)))
        {
            return { m_DragId };
        }

        OutlineItem& root = GetDocument().layout.root;
        std::vector<uint64_t> ids;
        for (const uint64_t id : GetEntityOrder())
        {
            const bool insideDragged = std::ranges::any_of(ids, [&](const uint64_t dragged)
            {
                return util::FindOutlineItem(*util::FindOutlineItem(root, dragged), id) != nullptr;
            });
            if (!insideDragged && std::ranges::contains(selected, ecs::Id(id)))
            {
                ids.push_back(id);
            }
        }
        return ids;
    }

    std::optional<OutlineWindow::DropTarget> OutlineWindow::FindDropTarget(const math::IntVec2& mousePos)
    {
        auto world = Application::Get()->GetWorld();
        const auto viewRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_ScrollViewEntity)->rect;
        if (!viewRect.Contains(mousePos))
        {
            return std::nullopt;
        }

        OutlineLayout& layout = GetDocument().layout;
        const std::vector<uint64_t> dragged = GetDraggedIds();
        const auto canMoveInto = [this, world, &layout, &dragged](const uint64_t container)
        {
            return std::ranges::all_of(dragged, [&](const uint64_t id)
            {
                if (!util::CanMoveOutlineItem(layout, id, container))
                {
                    return false;
                }

                const uint64_t parent = util::FindParentEntity(layout.root, container);
                const bool parentIsPrefab = parent != OutlineRoot && m_Nodes.at(parent).isPrefabReference;
                std::vector<uint64_t> entities;
                util::CollectTopEntities(*util::FindOutlineItem(layout.root, id), entities);
                return std::ranges::all_of(entities, [&](const uint64_t entity)
                {
                    if (world->GetParent(entity).id == parent)
                    {
                        return true;
                    }

                    const bool secondPrefabRoot = IsPrefabMode() && parent == OutlineRoot;
                    return !parentIsPrefab && !secondPrefabRoot && !m_Nodes.at(entity).isPrefabReference;
                });
            });
        };
        const auto firstStationary = [&dragged](const OutlineItem& container, std::vector<OutlineItem>::const_iterator it)
        {
            while (it != container.children.end() && std::ranges::contains(dragged, it->id))
            {
                ++it;
            }
            return it == container.children.end() ? OutlineRoot : it->id;
        };
        const int lineHeight = static_cast<int>(2.f * Application::Get()->GetWindow()->GetContentScale());
        int rowsBottom = viewRect.topLeft.y;
        for (const auto& [id, node] : m_Nodes)
        {
            if (world->GetComponent<se::ui::components::WidgetComponent>(node.node)->visibility != se::ui::Visibility::Visible)
            {
                continue;
            }

            const auto rect = world->GetComponent<se::ui::components::RectTransformComponent>(node.node)->rect;
            rowsBottom = std::max(rowsBottom, rect.topLeft.y + rect.size.y);
            if (!rect.Contains(mousePos))
            {
                continue;
            }

            const float fraction = static_cast<float>(mousePos.y - rect.topLeft.y) / static_cast<float>(rect.size.y);
            const bool canDropInto = canMoveInto(id);
            const auto* item = util::FindOutlineItem(layout.root, id);
            const bool expanded = !item->children.empty() &&
                (!m_Filter.empty() || !world->GetComponent<se::ui::components::TreeNodeComponent>(node.node)->collapsed);
            const bool overMiddle = fraction > 0.25f && fraction < 0.75f;
            if (canDropInto && (overMiddle || (fraction >= 0.75f && expanded)))
            {
                return DropTarget{
                    .container = id,
                    .before = overMiddle ? OutlineRoot : firstStationary(*item, item->children.begin()),
                    .indicator = { rect.topLeft, { lineHeight * 2, rect.size.y } }
                };
            }

            const auto* container = util::FindOutlineContainer(layout.root, id);
            if (!container || std::ranges::contains(dragged, id) || !canMoveInto(container->id))
            {
                return std::nullopt;
            }

            const bool above = fraction < 0.5f;
            uint64_t before = id;
            if (!above)
            {
                auto it = std::ranges::find(container->children, id, &OutlineItem::id);
                before = firstStationary(*container, ++it);
            }

            const int x = world->GetComponent<se::ui::components::RectTransformComponent>(node.textEntity)->rect.topLeft.x;
            const int y = above ? rect.topLeft.y : rect.topLeft.y + rect.size.y - lineHeight;
            return DropTarget{
                .container = container->id,
                .before = before,
                .indicator = { { x, y }, { viewRect.topLeft.x + viewRect.size.x - x, lineHeight } }
            };
        }

        if (mousePos.y >= rowsBottom && canMoveInto(OutlineRoot))
        {
            return DropTarget{ .indicator = { { viewRect.topLeft.x, rowsBottom }, { viewRect.size.x, lineHeight } } };
        }
        return std::nullopt;
    }

    void OutlineWindow::ShowDropIndicator(const std::optional<DropTarget>& target)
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
            m_DropIndicator = world->CreateEntity(m_Editor->GetEditorScene(), "Outline Drop Indicator");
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
        const auto& rect = target->indicator;
        transform->minX = static_cast<float>(rect.topLeft.x) * reciprocal;
        transform->maxX = static_cast<float>(rect.topLeft.x + rect.size.x) * reciprocal;
        transform->minY = static_cast<float>(rect.topLeft.y) * reciprocal;
        transform->maxY = static_cast<float>(rect.topLeft.y + rect.size.y) * reciprocal;
    }

    void OutlineWindow::EndDrag()
    {
        ShowDropIndicator(std::nullopt);
        m_DragId = OutlineRoot;
        m_Dragging = false;
    }

    void OutlineWindow::Update()
    {
        ToolWindow::Update();

        UpdateFilter();
        UpdateDrag();
        if (m_NeedsRebuild)
        {
            RebuildOutline();
        }

        auto world = Application::Get()->GetWorld();
        std::vector<ecs::Id> selectedNodes;
        for (const auto& entity : m_Editor->GetSelectedEntities())
        {
            if (const auto it = m_Nodes.find(entity.id); it != m_Nodes.end())
            {
                selectedNodes.push_back(it->second.node);
            }
        }
        world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeViewEntity)->selectedNodes = std::move(selectedNodes);
        auto inputComp = world->GetSingletonComponent<input::InputComponent>();
        auto mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(m_Window);
        for (const auto& event: mouseInput->mouseEvents)
        {
            if (event.button == input::MouseButton::Right && event.state == input::KeyState::Up)
            {
                se::ui::util::ContextMenuParams params = {
                    .fontSize = style::FontSize,
                    .mousePos = { inputComp->mouseX, inputComp->mouseY },
                    .scene = Application::Get()->GetEditor()->GetEditorScene()
                };
                params.AddOption("Create Entity", []()
                {
                    Transactions::Get()->PushEntityAction({ ecs::InvalidEntity },
                        [](TransactionEntities& entities)
                        {
                            auto* app = Application::Get();
                            const ecs::Id previous = entities[0];
                            const ecs::Id created = app->GetWorld()->CreateEntity(app->GetEditor()->GetLoadedScene(), "New Entity");
                            if (previous != ecs::InvalidEntity)
                            {
                                Transactions::Get()->Remap({ previous }, { created });
                            }
                            entities[0] = created;
                        },
                        [](TransactionEntities& entities)
                        {
                            auto* world = Application::Get()->GetWorld();
                            if (world->IsAlive(entities[0]))
                            {
                                world->DestroyEntity(entities[0]);
                            }
                        });
                });

                if (CanEditLayout())
                {
                    params.AddOption("Create Folder", [this]()
                    {
                        EditLayout([](OutlineLayout& layout)
                        {
                            util::AddOutlineFolder(layout, OutlineRoot, "New Folder");
                        });
                    });
                }

                se::ui::util::CreateContextMenu(params);
            }
        }
    }

    void OutlineWindow::AddNodeUI(const uint64_t id, OutlineNode node, const bool collapsed, se::ui::components::RectTransformComponent* treeViewRect)
    {
        SPARK_PROFILE_BEGIN_BLOCK("Outline::AddEntityUI");
        auto* world = Application::Get()->GetWorld();
        auto editor = Application::Get()->GetEditor();
        const ecs::Id parentNode = node.container == OutlineRoot ? m_TreeViewEntity : m_Nodes.at(node.container).node;
        const bool isFolder = util::IsOutlineFolder(id);

        const auto addFolder = [this, id]()
        {
            EditLayout([id](OutlineLayout& layout)
            {
                util::AddOutlineFolder(layout, id, "New Folder");
            });
        };

        std::vector<std::pair<std::string, std::function<void()>>> contextOptions = {
            std::make_pair("Rename", [this, id]() { BeginRename(id); })
        };
        if (isFolder)
        {
            contextOptions.emplace_back("New Folder", addFolder);
            contextOptions.emplace_back("Delete Folder", [this, id]()
            {
                EditLayout([id](OutlineLayout& layout)
                {
                    util::RemoveOutlineFolder(layout, id);
                });
            });
        }
        else
        {
            const ecs::Id entity = id;
            contextOptions.emplace_back("New Folder", [this, id]()
            {
                EditLayout([id](OutlineLayout& layout)
                {
                    if (const auto* container = util::FindOutlineContainer(layout.root, id))
                    {
                        util::AddOutlineFolder(layout, container->id, "New Folder", id);
                    }
                });
            });
            contextOptions.emplace_back("Open Properties Window", [entity, editor]()
            {
                editor->OpenPropertiesWindow(entity);
            });
            contextOptions.insert(contextOptions.end(), {
                std::make_pair("Delete Entity",
                    [entity, editor]()
                    {
                        editor->DeleteEntities({ entity });
                    }),
                std::make_pair("Add Child",
                    [entity]()
                    {
                        Transactions::Get()->PushEntityAction({ entity, ecs::InvalidEntity },
                            [](TransactionEntities& entities)
                            {
                                auto* app = Application::Get();
                                auto* world = app->GetWorld();
                                auto editor = app->GetEditor();
                                if (!world->IsAlive(entities[0]))
                                {
                                    return;
                                }
                                const ecs::Id previous = entities[1];
                                const ecs::Id child = world->CreateEntity(editor->GetModeManager().IsEditingPrefab() ? editor->GetModeManager().GetAssetScene() : editor->GetLoadedScene(), "New Child");
                                world->AddChild(entities[0], child);
                                if (previous != ecs::InvalidEntity)
                                {
                                    Transactions::Get()->Remap({ previous }, { child });
                                }
                                entities[1] = child;
                            },
                            [](TransactionEntities& entities)
                            {
                                auto* world = Application::Get()->GetWorld();
                                if (world->IsAlive(entities[1]))
                                {
                                    world->DestroyEntity(entities[1]);
                                }
                            });
                    }),
            });
            if (!node.isPrefabReference)
            {
                contextOptions.emplace_back("New Child Folder", addFolder);
            }
        }

        const std::string name = node.name;
        se::ui::util::TreeNodeParams params = {
            .treeViewEntity = m_TreeViewEntity,
            .parentNode = parentNode,
            .name = name,
            .scene = editor->GetEditorScene(),
            .treeViewRect = treeViewRect,
            .contextOptions = std::move(contextOptions),
            .collapsed = collapsed,
            .icon = isFolder ? "/engine_assets/textures/editor_folder.sass" : "/engine_assets/textures/editor_entity.sass",
        };
        SPARK_PROFILE_BEGIN_BLOCK("Outline::InsertTreeNode");
        auto treeNode = se::ui::util::InsertTreeNode(params);
        SPARK_PROFILE_END_BLOCK
        SubscribeRename(id, treeNode.text);
        treeNode.text->text = name;
        if (isFolder)
        {
            treeNode.text->textColour = style::FolderColour;
            world->GetComponent<se::ui::components::RectTransformComponent>(treeNode.textEntity)->maxX = FolderCountWidth;
            node.countEntity = AddFolderCount(treeNode.entity);
        }
        else if (node.isPrefabReference)
        {
            treeNode.text->textColour = style::PrefabColour;
        }
        node.node = treeNode.entity;
        node.textEntity = treeNode.textEntity;
        m_Nodes.insert_or_assign(id, std::move(node));

        if (!isFolder)
        {
            std::function<void()> selectedCb = [id, this]()
            {
                if (!m_Dragging)
                {
                    SelectNode(id);
                }
            };
            treeNode.treeNode->onSelected.Subscribe(std::move(selectedCb));
        }
    }

    ecs::Id OutlineWindow::AddFolderCount(const ecs::Id& node) const
    {
        auto* world = Application::Get()->GetWorld();
        const ecs::Id count = world->CreateEntity(m_Editor->GetEditorScene(), "Folder Count");
        auto* text = world->AddComponent<se::ui::components::TextComponent>(count);
        text->font = style::FontPath;
        text->fontSize = style::FontSizeSmall;
        text->textColour = style::SecondaryTextColour;
        text->alignment = se::ui::text::Alignment::Right;
        auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(count);
        rect->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        rect->minX = FolderCountWidth;
        rect->maxX = 6.f;
        rect->minY = 4.f;
        world->AddComponent<se::ui::components::WidgetComponent>(count);
        world->AddChild(node, count);
        return count;
    }

    void OutlineWindow::SelectNode(const uint64_t id)
    {
        const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
        std::vector<ecs::Id> selected = m_Editor->GetSelectedEntities();

        if (input::InputUtil::IsSuperDown(input) || input::InputUtil::IsCtrlDown(input))
        {
            if (std::erase(selected, ecs::Id(id)) == 0)
            {
                selected.emplace_back(id);
            }
            m_SelectionAnchor = id;
            m_Editor->SelectEntities(std::move(selected));
            return;
        }

        if (input::InputUtil::IsShiftDown(input) && !selected.empty())
        {
            if (!std::ranges::contains(selected, ecs::Id(m_SelectionAnchor)))
            {
                m_SelectionAnchor = selected.back();
            }

            std::vector<uint64_t> visible = GetEntityOrder();
            std::erase_if(visible, [this](const uint64_t entity)
            {
                const auto it = m_Nodes.find(entity);
                return it == m_Nodes.end() || Application::Get()->GetWorld()->GetComponent<se::ui::components::WidgetComponent>(it->second.node)->visibility != se::ui::Visibility::Visible;
            });

            auto first = std::ranges::find(visible, m_SelectionAnchor);
            auto last = std::ranges::find(visible, id);
            if (first != visible.end() && last != visible.end())
            {
                if (last < first)
                {
                    std::swap(first, last);
                }
                m_Editor->SelectEntities({ first, last + 1 });
                return;
            }
        }

        m_SelectionAnchor = id;
        m_Editor->SelectEntity(id);
    }

    void OutlineWindow::BeginRename(const uint64_t id)
    {
        const auto it = m_Nodes.find(id);
        if (it == m_Nodes.end())
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const auto& textEntity = it->second.textEntity;
        auto* text = world->GetComponent<se::ui::components::EditableTextComponent>(textEntity);
        auto* keyInput = world->GetComponent<se::ui::components::KeyInputComponent>(textEntity);
        auto* mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(textEntity);
        se::ui::util::SetEditTextMouseInputEnabled(mouseComp, true);

        mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(it->second.node);
        mouseComp->enabled = false;

        if (!text->inEditMode)
        {
            se::ui::util::BeginEditingText(nullptr, textEntity, *text, *keyInput);
            se::ui::util::SetCaretPos(*text, static_cast<int>(text->text.size()));
            text->selectionStart = 0;
            text->selectionEnd = static_cast<int>(text->editText.size());
        }
    }

    void OutlineWindow::EndRename(const uint64_t id, const std::string& name)
    {
        const auto it = m_Nodes.find(id);
        if (it == m_Nodes.end())
        {
            return;
        }

        auto* world = Application::Get()->GetWorld();
        auto* mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(it->second.textEntity);
        se::ui::util::SetEditTextMouseInputEnabled(mouseComp, false);
        world->GetComponent<se::ui::components::EditableTextComponent>(it->second.textEntity)->text = name;
        it->second.name = name;

        mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(it->second.node);
        mouseComp->enabled = true;

        if (!m_Filter.empty())
        {
            ApplyFilter();
        }
    }

    void OutlineWindow::SubscribeRename(const uint64_t id, se::ui::components::EditableTextComponent* text)
    {
        text->onCancelled.Subscribe([this, id]()
        {
            EndRename(id, m_Nodes.at(id).name);
        });

        if (util::IsOutlineFolder(id))
        {
            text->onComitted.Subscribe([this, id](const std::string& newName)
            {
                EndRename(id, newName);
                EditLayout([id, newName](OutlineLayout& layout)
                {
                    if (auto* item = util::FindOutlineItem(layout.root, id))
                    {
                        item->folderName = newName;
                    }
                });
                m_NeedsRebuild = true;
            });
            return;
        }

        text->onComitted.Subscribe([this, id](const std::string& newName)
        {
            const ecs::Id entity = id;
            auto* world = Application::Get()->GetWorld();
            const std::string oldName = *world->GetName(entity);
            const auto rename = [this, entity](const std::string& name)
            {
                auto* world = Application::Get()->GetWorld();
                world->RenameEntity(entity, name);
                if (m_Editor->GetSelectedEntity() == entity)
                {
                    m_Editor->SelectEntity(entity, true);
                }
                EndRename(entity.id, name);
            };
            Transactions::Get()->PushAction([rename, newName]() { rename(newName); },
                [rename, oldName]() { rename(oldName); });
        });
    }
}
