#include "ShaderOutlineWindow.h"

#include "GraphShaderEditorWindow.h"
#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/input/InputComponent.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/asset/font/Font.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/CollapsingHeaderComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/CollapsingHeaderUtil.h"
#include "engine/ui/util/ComboBoxUtil.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "engine/ui/util/RectTransformUtil.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/WindowUtil.h"

namespace se::editor::ui
{
    using se::ui::Anchors;
    using se::ui::components::ButtonComponent;
    using se::ui::components::CollapsingHeaderComponent;
    using se::ui::components::EditableTextComponent;
    using se::ui::components::HoverHighlightComponent;
    using se::ui::components::ImageComponent;
    using se::ui::components::MouseInputComponent;
    using se::ui::components::RectTransformComponent;
    using se::ui::components::TextComponent;
    using se::ui::components::VerticalBoxComponent;
    using se::ui::components::WidgetComponent;

    static constexpr float FunctionHeight = 22.f;
    using util::AddEditableText;
    using util::CreateBox;
    using util::CreateWidget;
    using util::GetRect;
    using util::Invalidate;

    static constexpr const char* HoveredMaterial = "/engine_assets/materials/editor_tree_hovered.sass";
    static constexpr const char* SelectedMaterial = "/engine_assets/materials/editor_tree_selected.sass";

    void ShaderOutlineWindow::ConstructUI()
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        RectTransformComponent* windowTransform;
        se::ui::components::WindowComponent* windowComp;
        se::ui::components::TitleBarComponent* titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        m_Window = se::ui::util::CreateWindow(&windowTransform, &windowComp, &titleBarComp, contentArea, titleArea,
                                              "Shader Outline", scene, m_OnClose);
        windowTransform->anchors = { 0.f, 0.f, 0.f, 0.f };

        const auto scrollBox = se::ui::util::CreateScrollBox(scene);
        world->AddChild(contentArea, scrollBox.scrollBoxEntity);
        const ecs::Id list = CreateBox(scene, scrollBox.scrollViewEntity, 5.f);
        auto* listBox = world->GetComponent<VerticalBoxComponent>(list);
        listBox->paddingLeft = 2;
        listBox->paddingRight = 15;

        const auto guarded = [alive = std::weak_ptr(m_Alive)](std::function<void()> callback)
        {
            return [alive, callback = std::move(callback)]()
            {
                if (!alive.expired())
                {
                    callback();
                }
            };
        };
        m_FunctionSection = util::CreateSection(scene, list, "Functions", guarded([this]() { m_Graph->AddFunction(); }));
    }

    void ShaderOutlineWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
        m_Alive.reset();
        m_Functions.clear();
        m_FunctionRows.clear();
        m_Renaming.reset();
    }

    ShaderOutlineWindow::FunctionRow ShaderOutlineWindow::AddFunctionRow(const size_t index)
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        const ecs::Id row = CreateWidget(scene, m_FunctionSection.list, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        GetRect(row).minHeight = FunctionHeight;
        world->AddComponent<ImageComponent>(row);
        world->AddComponent<MouseInputComponent>(row);
        world->AddComponent<HoverHighlightComponent>(row);

        const ecs::Id label = AddEditableText(scene, row, [this, alive = std::weak_ptr(m_Alive), index](const std::string& text)
        {
            if (!alive.expired() && index < m_Functions.size())
            {
                m_Graph->RenameFunction(m_Functions[index], text);
                m_Functions.clear();
            }
        });
        GetRect(label).minX = 6.f;
        GetRect(label).minY = 4.f;
        se::ui::util::SetEditTextMouseInputEnabled(world->GetComponent<MouseInputComponent>(label), false);

        return { row, label };
    }

    void ShaderOutlineWindow::ShowFunctionMenu(const size_t index)
    {
        const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
        se::ui::util::ContextMenuParams params = {
            .fontSize = style::FontSize,
            .mousePos = { input->mouseX, input->mouseY },
            .scene = m_Editor->GetEditorScene()
        };
        const auto option = [this, &params](const std::string& name, std::function<void()> callback)
        {
            params.AddOption(name, [alive = std::weak_ptr(m_Alive), callback = std::move(callback)]()
            {
                if (!alive.expired())
                {
                    callback();
                }
            });
        };
        option("New Function", [this]() { m_Graph->AddFunction(); });
        if (index > 0)
        {
            option("Rename", [this, index]() { m_Renaming = index; });
            option("Delete", [this, index]()
            {
                if (index < m_Functions.size())
                {
                    m_Graph->RemoveFunction(m_Functions[index]);
                }
            });
        }
        se::ui::util::CreateContextMenu(params);
    }

    void ShaderOutlineWindow::RefreshFunctions()
    {
        std::vector<std::string> functions = { "main" };
        for (const auto& name : m_Graph->GetFunctionNames())
        {
            functions.push_back(name);
        }
        const auto& active = m_Graph->GetActiveFunction();
        if (functions == m_Functions && active == m_ActiveFunction && functions.size() == m_FunctionRows.size())
        {
            return;
        }
        m_Functions = std::move(functions);
        m_ActiveFunction = active;

        auto world = Application::Get()->GetWorld();
        const bool resized = m_Functions.size() != m_FunctionRows.size();
        while (m_FunctionRows.size() > m_Functions.size())
        {
            world->DestroyEntity(m_FunctionRows.back().row);
            m_FunctionRows.pop_back();
        }
        while (m_FunctionRows.size() < m_Functions.size())
        {
            m_FunctionRows.push_back(AddFunctionRow(m_FunctionRows.size()));
        }
        for (size_t i = 0; i < m_Functions.size(); ++i)
        {
            const bool isActive = i == 0 ? m_ActiveFunction.empty() : m_Functions[i] == m_ActiveFunction;
            auto* highlight = world->GetComponent<HoverHighlightComponent>(m_FunctionRows[i].row);
            highlight->normal = isActive ? std::make_shared<render::MaterialInstance>(SelectedMaterial) : nullptr;
            highlight->highlighted = std::make_shared<render::MaterialInstance>(isActive ? SelectedMaterial : HoveredMaterial);
            world->GetComponent<EditableTextComponent>(m_FunctionRows[i].label)->text = m_Functions[i];
        }
        if (resized)
        {
            Invalidate(m_FunctionSection);
        }
    }

    void ShaderOutlineWindow::UpdateFunctionClicks()
    {
        auto world = Application::Get()->GetWorld();
        for (size_t i = 0; i < m_FunctionRows.size(); ++i)
        {
            const auto* mouse = world->GetComponent<MouseInputComponent>(m_FunctionRows[i].row);
            if (!mouse || !mouse->hovered)
            {
                continue;
            }
            for (const auto& event : mouse->mouseEvents)
            {
                if (event.state != input::KeyState::Up)
                {
                    continue;
                }
                if (event.button == input::MouseButton::Left)
                {
                    if (i < m_Functions.size())
                    {
                        m_Graph->OpenFunction(i == 0 ? std::string{} : m_Functions[i]);
                    }
                }
                else if (event.button == input::MouseButton::Right)
                {
                    ShowFunctionMenu(i);
                }
            }
        }
    }

    void ShaderOutlineWindow::Update()
    {
        UpdateFunctionClicks();
        RefreshFunctions();

        if (m_Renaming && *m_Renaming < m_FunctionRows.size())
        {
            auto world = Application::Get()->GetWorld();
            const ecs::Id label = m_FunctionRows[*m_Renaming].label;
            auto* text = world->GetComponent<EditableTextComponent>(label);
            if (text->vertBuffer)
            {
                se::ui::util::BeginEditingText(nullptr, label, *text, *world->GetComponent<se::ui::components::KeyInputComponent>(label));
                text->selectionStart = 0;
                text->selectionEnd = static_cast<int>(text->editText.size());
                se::ui::util::SetCaretPos(*text, text->selectionEnd);
                m_Renaming.reset();
            }
        }
    }
}
