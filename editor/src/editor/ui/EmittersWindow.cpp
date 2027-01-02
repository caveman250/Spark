#include "EmittersWindow.h"

#include "editor/Editor.h"
#include "editor/modes/ParticleEditorMode.h"
#include "editor/ui/Style.h"
#include "editor/ui/util/ButtonUtil.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/TreeNodeComponent.h"
#include "engine/ui/components/TreeViewComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/TreeViewUtil.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui
{
    static constexpr float AddButtonHeight = 24.f;

    void EmittersWindow::ConstructUI()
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
                                              "Emitters",
                                              scene,
                                              [mode = m_Mode]() { mode->RequestExit(); });
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };

        const auto container = world->CreateEntity(scene, "Emitter List");
        auto containerRect = world->AddComponent<se::ui::components::RectTransformComponent>(container);
        containerRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        containerRect->maxY = AddButtonHeight + 4.f;
        world->AddComponent<se::ui::components::WidgetComponent>(container);
        world->AddChild(contentArea, container);

        auto scrollBox = se::ui::util::CreateScrollBox(scene);
        world->AddChild(container, scrollBox.scrollBoxEntity);

        se::ui::components::RectTransformComponent* treeRect = nullptr;
        se::ui::components::TreeViewComponent* treeView = nullptr;
        m_TreeView = se::ui::util::CreateTreeView(&treeView, &treeRect, scene);
        treeRect->anchors = { 0.f, 1.f, 0.f, 0.f };
        treeRect->maxY = 5;
        world->AddChild(scrollBox.scrollViewEntity, m_TreeView);

        const ecs::Id addButton = util::CreateButton({
            .parent = contentArea,
            .name = "Add Emitter Button",
            .anchors = { .left = 0.f, .right = 1.f, .top = 1.f, .bottom = 1.f },
            .minX = 4.f,
            .maxX = 4.f,
            .minY = -(AddButtonHeight + 2.f),
            .maxY = -2.f,
            .onClick = [mode = m_Mode] { mode->AddEmitter(); }
        });
        util::AddButtonLabel(addButton, "Add Emitter", 4.f);
    }

    void EmittersWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
        m_Nodes.clear();
    }

    void EmittersWindow::Update()
    {
        auto world = Application::Get()->GetWorld();
        if (!world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeView))
        {
            return;
        }

        const auto& emitters = m_Mode->GetEmitters();
        if (!std::ranges::equal(emitters, m_Nodes, {}, {}, &Node::emitter))
        {
            RebuildNodes();
            return;
        }

        std::vector<ecs::Id> selected;
        for (const auto& node : m_Nodes)
        {
            auto* text = world->GetComponent<se::ui::components::EditableTextComponent>(node.text);
            if (!text)
            {
                return;
            }

            text->text = node.emitter->enabled ? node.emitter->name : std::format("{} (disabled)", node.emitter->name);
            if (node.emitter == m_Mode->GetSelectedEmitter())
            {
                selected.push_back(node.node);
            }
        }
        world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeView)->selectedNodes = std::move(selected);

        if (const auto* mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(m_Window))
        {
            for (const auto& event : mouseInput->mouseEvents)
            {
                if (event.button == input::MouseButton::Right && event.state == input::KeyState::Up)
                {
                    OpenContextMenu();
                }
            }
        }
    }

    void EmittersWindow::RebuildNodes()
    {
        auto world = Application::Get()->GetWorld();
        for (const auto& node : m_Nodes)
        {
            world->DestroyEntity(node.node);
        }
        m_Nodes.clear();

        auto* treeRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_TreeView);
        for (auto* emitter : m_Mode->GetEmitters())
        {
            se::ui::util::TreeNodeParams params = {
                .treeViewEntity = m_TreeView,
                .parentNode = m_TreeView,
                .name = emitter->name,
                .scene = m_Editor->GetEditorScene(),
                .treeViewRect = treeRect,
                .contextOptions = {
                    { "Duplicate", [mode = m_Mode, emitter]() { mode->DuplicateEmitter(emitter); } },
                    { "Enable / Disable", [mode = m_Mode, emitter]() { mode->ToggleEmitter(emitter); } },
                    { "Move Up", [mode = m_Mode, emitter]() { mode->MoveEmitter(emitter, -1); } },
                    { "Move Down", [mode = m_Mode, emitter]() { mode->MoveEmitter(emitter, 1); } },
                    { "Delete", [mode = m_Mode, emitter]() { mode->RemoveEmitter(emitter); } }
                },
                .icon = "/engine_assets/textures/editor_emitter.sass"
            };
            auto treeNode = se::ui::util::InsertTreeNode(params);
            treeNode.text->text = emitter->name;
            treeNode.treeNode->onSelected.Subscribe([mode = m_Mode, emitter]()
            {
                mode->SelectEmitter(emitter);
            });
            m_Nodes.push_back({ .emitter = emitter, .node = treeNode.entity, .text = treeNode.textEntity });
        }

        world->GetComponent<se::ui::components::TreeViewComponent>(m_TreeView)->dirty = true;
        treeRect->needsLayout = true;
    }

    void EmittersWindow::OpenContextMenu() const
    {
        const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
        se::ui::util::ContextMenuParams params = {
            .fontSize = style::FontSize,
            .mousePos = { input->mouseX, input->mouseY },
            .scene = m_Editor->GetEditorScene()
        };
        params.AddOption("Add Emitter", [mode = m_Mode]() { mode->AddEmitter(); });
        se::ui::util::CreateContextMenu(params);
    }
}
