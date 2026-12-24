#include "OutlineWindow.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/profiling/Profiler.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/TreeNodeComponent.h"
#include "engine/ui/components/TreeViewComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/TreeViewUtil.h"
#include "engine/ui/util/WindowUtil.h"
#include "editor/Transactions.h"

namespace se::editor::ui
{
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

        auto scrollBox = ::se::ui::util::CreateScrollBox(editor->GetEditorScene());
        world->AddChild(childArea, scrollBox.scrollBoxEntity);

        se::ui::components::RectTransformComponent* transformComp = nullptr;
        se::ui::components::TreeViewComponent* treeViewComp = nullptr;
        m_TreeViewEntity = ::se::ui::util::CreateTreeView(&treeViewComp, &transformComp, editor->GetEditorScene());
        world->AddChild(scrollBox.scrollViewEntity, m_TreeViewEntity);
        transformComp->anchors = { 0.f, 1.f, 0.f, 0.f };
        transformComp->maxX = 15;
        transformComp->minX = 5;
        transformComp->maxY = 5;

        m_Nodes.clear();
        m_Valid = true;

        RebuildOutline();
    }

    void OutlineWindow::DestroyUI()
    {
        m_Valid = false;
    }

    void OutlineWindow::RebuildOutline()
    {
        if (!m_Valid)
        {
            return;
        }

        SPARK_PROFILE_FUNCTION();
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        SPARK_PROFILE_BEGIN_BLOCK("Outline::CollectEntries");
        std::vector<std::pair<ecs::Id, OutlineNode>> entries;
        for (const auto& entity : world->GetRootEntities())
        {
            if (*entity.scene == editor->GetEditorScene() ||
                *entity.scene == world->GetDefaultScene())
            {
                continue;
            }

            bool isPrefabMode = editor->GetMode() == EditorMode::Prefab;
            if (isPrefabMode != (*entity.scene == editor->GetPrefabEditorScene()))
            {
                continue;
            }

            CollectEntries(world, entity, ecs::InvalidEntity, entries);
        }
        SPARK_PROFILE_END_BLOCK

        SPARK_PROFILE_BEGIN_BLOCK("Outline::DestroyNodes");
        std::unordered_map<ecs::Id, OutlineNode> keptNodes;
        for (const auto& [entity, entry] : entries)
        {
            const auto it = m_Nodes.find(entity);
            if (it != m_Nodes.end() &&
                it->second.parent == entry.parent &&
                it->second.isPrefabReference == entry.isPrefabReference &&
                (entry.parent == ecs::InvalidEntity || keptNodes.contains(entry.parent)))
            {
                keptNodes.emplace(entity, it->second);
            }
        }

        bool removedNodes = false;
        for (const auto& [entity, node] : m_Nodes)
        {
            if (!keptNodes.contains(entity))
            {
                world->DestroyEntity(node.node);
                removedNodes = true;
            }
        }
        m_Nodes = std::move(keptNodes);
        SPARK_PROFILE_END_BLOCK

        auto treeViewRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_TreeViewEntity);
        if (removedNodes)
        {
            world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeViewEntity)->dirty = true;
            treeViewRect->needsLayout = true;
        }

        SPARK_PROFILE_BEGIN_BLOCK("Outline::CreateNodes");
        for (auto& [entity, entry] : entries)
        {
            const auto it = m_Nodes.find(entity);
            if (it == m_Nodes.end())
            {
                AddEntityUI(world, entity, std::move(entry), treeViewRect);
            }
            else if (it->second.name != entry.name)
            {
                world->GetComponent<se::ui::components::EditableTextComponent>(it->second.textEntity)->text = entry.name;
                it->second.name = entry.name;
            }
        }
    }

    void OutlineWindow::CollectEntries(ecs::World* world, const ecs::Id& entity, const ecs::Id& parent, std::vector<std::pair<ecs::Id, OutlineNode>>& entries) const
    {
        const bool isPrefabReference = bits::GetFlag(*entity.flags, ecs::IdFlags::PrefabEntity) && m_Editor->GetMode() != EditorMode::Prefab;
        entries.emplace_back(entity, OutlineNode{ .parent = parent, .name = *entity.name, .isPrefabReference = isPrefabReference });

        if (isPrefabReference)
        {
            return;
        }

        for (const auto& child : world->GetChildren(entity))
        {
            CollectEntries(world, child, entity, entries);
        }
    }

    void OutlineWindow::Update()
    {
        ToolWindow::Update();

        auto world = Application::Get()->GetWorld();
        auto inputComp = world->GetSingletonComponent<input::InputComponent>();
        auto mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(m_Window);
        for (const auto& event: mouseInput->mouseEvents)
        {
            if (event.button == input::MouseButton::Right && event.state == input::KeyState::Up)
            {
                se::ui::util::ContextMenuParams params = {
                    .fontSize = 14,
                    .mousePos = { inputComp->mouseX, inputComp->mouseY },
                    .scene = Application::Get()->GetEditor()->GetEditorScene()
                };
                params.AddOption("Create Entity", []()
                {
                    Transactions::Get()->PushAction<CreateEntityState>([]()
                    {
                        auto* app = Application::Get();
                        auto* world = app->GetWorld();
                        auto editor = app->GetEditor();
                        const auto& entity = world->CreateEntity(editor->GetLoadedScene(), "New Entity");
                        auto* state = Transactions::Get()->GetRedoState<CreateEntityState>();
                        state->entity = entity;
                    },
                    []()
                    {
                        auto* app = Application::Get();
                        auto* world = app->GetWorld();
                        auto* state = Transactions::Get()->GetUndoState<CreateEntityState>();
                        world->DestroyEntity(state->entity);
                    });
                });

                se::ui::util::CreateContextMenu(params);
            }
        }
    }

    void OutlineWindow::AddEntityUI(ecs::World* world, const ecs::Id& entity, OutlineNode entry, se::ui::components::RectTransformComponent* treeViewRect)
    {
        SPARK_PROFILE_BEGIN_BLOCK("Outline::AddEntityUI");
        auto editor = Application::Get()->GetEditor();
        const ecs::Id parentNode = entry.parent == ecs::InvalidEntity ? m_TreeViewEntity : m_Nodes.at(entry.parent).node;

        se::ui::util::TreeNodeParams params = {
            .treeViewEntity = m_TreeViewEntity,
            .parentNode = parentNode,
            .name = *entity.name,
            .scene = editor->GetEditorScene(),
            .treeViewRect = treeViewRect,
            .contextOptions = {
                std::make_pair("Rename",
                    [this, entity]()
                    {
                        auto* world = Application::Get()->GetWorld();
                        const auto& textEntity = m_Nodes.at(entity).textEntity;
                        auto* text = world->GetComponent<se::ui::components::EditableTextComponent>(textEntity);
                        auto* keyInput = world->GetComponent<se::ui::components::KeyInputComponent>(textEntity);
                        auto* mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(textEntity);
                        se::ui::util::SetEditTextMouseInputEnabled(mouseComp, true);

                        const auto& treeNodeEntity = m_Nodes.at(entity).node;
                        mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(treeNodeEntity);
                        mouseComp->enabled = false;

                        if (!text->inEditMode)
                        {
                            se::ui::util::BeginEditingText(nullptr, textEntity, *text, *keyInput);
                            se::ui::util::SetCaretPos(*text, static_cast<int>(text->text.size()));
                            text->selectionStart = 0;
                            text->selectionEnd = static_cast<int>(text->editText.size());
                        }
                    }),
                std::make_pair("Delete Entity",
                    [entity, editor]()
                    {
                        editor->DeleteEntity(entity);
                    }),
                std::make_pair("Add Child",
                    [entity]()
                    {
                        Transactions::Get()->PushAction<CreateEntityState>([entity]()
                        {
                            auto* app = Application::Get();
                            auto* world = app->GetWorld();
                            auto editor = app->GetEditor();
                            const auto& child = world->CreateEntity(editor->GetMode() == EditorMode::Prefab ? editor->GetPrefabEditorScene() : editor->GetLoadedScene(), "New Child");
                            world->AddChild(entity, child);
                            auto* state = Transactions::Get()->GetRedoState<CreateEntityState>();
                            state->entity = child;
                        },
                        []()
                        {
                            auto* app = Application::Get();
                            auto* world = app->GetWorld();
                            auto* state = Transactions::Get()->GetUndoState<CreateEntityState>();
                            world->DestroyEntity(state->entity);
                        });
                    }),
            },
        };
        SPARK_PROFILE_BEGIN_BLOCK("Outline::InsertTreeNode");
        auto treeNode = se::ui::util::InsertTreeNode(params);
        SPARK_PROFILE_END_BLOCK
        treeNode.text->onComitted.Subscribe([this, entity, world, editor](const std::string& newName)
        {
            std::string oldName = *world->GetName(entity);
            Transactions::Get()->PushAction([this, world, entity, newName, editor]()
            {
                world->RenameEntity(entity, newName);
                if (editor->GetSelectedEntity() == entity)
                {
                    editor->SelectEntity(entity, true);
                }

                const auto it = m_Nodes.find(entity);
                if (it == m_Nodes.end())
                {
                    return;
                }
                auto* mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(it->second.textEntity);
                auto* textComp = world->GetComponent<se::ui::components::EditableTextComponent>(it->second.textEntity);
                se::ui::util::SetEditTextMouseInputEnabled(mouseComp, false);
                textComp->text = newName;
                it->second.name = newName;

                mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(it->second.node);
                mouseComp->enabled = true;
            },
            [this, world, entity, oldName, editor]()
            {
                world->RenameEntity(entity, oldName);
                if (editor->GetSelectedEntity() == entity)
                {
                    editor->SelectEntity(entity, true);
                }

                const auto it = m_Nodes.find(entity);
                if (it == m_Nodes.end())
                {
                    return;
                }
                auto* mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(it->second.textEntity);
                auto* textComp = world->GetComponent<se::ui::components::EditableTextComponent>(it->second.textEntity);
                se::ui::util::SetEditTextMouseInputEnabled(mouseComp, false);
                textComp->text = oldName;
                it->second.name = oldName;

                mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(it->second.node);
                mouseComp->enabled = true;
            });
        });
        treeNode.text->onCancelled.Subscribe([this, entity, world]()
        {
            const auto& node = m_Nodes.at(entity);
            auto* mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(node.textEntity);
            se::ui::util::SetEditTextMouseInputEnabled(mouseComp, false);

            mouseComp = world->GetComponent<se::ui::components::MouseInputComponent>(node.node);
            mouseComp->enabled = true;
        });
        treeNode.text->text = entry.name;
        if (entry.isPrefabReference)
        {
            treeNode.text->textColour = math::Vec3(0.2f, 0.8f, 1.0f);
        }
        entry.node = treeNode.entity;
        entry.textEntity = treeNode.textEntity;
        m_Nodes.insert_or_assign(entity, std::move(entry));

        std::function<void()> selectedCb = [entity, this]()
        {
            m_Editor->SelectEntity(entity);
        };
        treeNode.treeNode->onSelected.Subscribe(std::move(selectedCb));
    }
}
