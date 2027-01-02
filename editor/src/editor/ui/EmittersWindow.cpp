#include "EmittersWindow.h"

#include "editor/Editor.h"
#include "editor/modes/ParticleEditorMode.h"
#include "engine/Application.h"
#include "engine/input/InputComponent.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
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
        treeRect->minX = 5;
        treeRect->maxX = 15;
        treeRect->maxY = 5;
        world->AddChild(scrollBox.scrollViewEntity, m_TreeView);

        const auto addButton = world->CreateEntity(scene, "Add Emitter Button");
        auto buttonRect = world->AddComponent<se::ui::components::RectTransformComponent>(addButton);
        buttonRect->anchors = { .left = 0.f, .right = 1.f, .top = 1.f, .bottom = 1.f };
        buttonRect->minX = 4;
        buttonRect->maxX = 4;
        buttonRect->minY = -(AddButtonHeight + 2.f);
        buttonRect->maxY = -2.f;
        world->AddComponent<se::ui::components::ImageComponent>(addButton);
        auto button = world->AddComponent<se::ui::components::ButtonComponent>(addButton);
        button->image = "/engine_assets/textures/editor_panel_button.sass";
        button->hoveredImage = "/engine_assets/textures/editor_panel_button_hovered.sass";
        button->pressedImage = "/engine_assets/textures/editor_button_pressed.sass";
        button->onReleased.Subscribe([mode = m_Mode](const input::MouseButton mouseButton, bool)
        {
            if (mouseButton == input::MouseButton::Left)
            {
                mode->AddEmitter();
            }
        });
        world->AddChild(contentArea, addButton);

        const auto label = world->CreateEntity(scene, "Add Emitter Text");
        auto text = world->AddComponent<se::ui::components::TextComponent>(label);
        text->font = "/engine_assets/fonts/CascadiaCode.sass";
        text->fontSize = 14;
        text->text = "Add Emitter";
        text->alignment = se::ui::text::Alignment::Center;
        auto labelRect = world->AddComponent<se::ui::components::RectTransformComponent>(label);
        labelRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        labelRect->minY = 4;
        world->AddComponent<se::ui::components::WidgetComponent>(label);
        world->AddChild(addButton, label);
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
                }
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
            .fontSize = 14,
            .mousePos = { input->mouseX, input->mouseY },
            .scene = m_Editor->GetEditorScene()
        };
        params.AddOption("Add Emitter", [mode = m_Mode]() { mode->AddEmitter(); });
        se::ui::util::CreateContextMenu(params);
    }
}
