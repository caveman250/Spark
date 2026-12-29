#include "ShaderOutlineWindow.h"

#include "GraphShaderEditorWindow.h"
#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/input/InputComponent.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/asset/font/Font.h"
#include "engine/time/TimeUtil.h"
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
    static constexpr int FontSize = 14;
    static constexpr float BorderSize = 2.f;
    static constexpr const char* FontPath = "/engine_assets/fonts/CascadiaCode.sass";
    static constexpr const char* DarkMaterial = "/engine_assets/materials/editor_darkbg.sass";
    static constexpr const char* LightMaterial = "/engine_assets/materials/editor_lightbg.sass";
    static constexpr const char* ContainerMaterial = "/engine_assets/materials/editor_containerbg.sass";
    static constexpr const char* HoveredMaterial = "/engine_assets/materials/editor_tree_hovered.sass";
    static constexpr const char* SelectedMaterial = "/engine_assets/materials/editor_tree_selected.sass";
    static constexpr const char* PlusTexture = "/engine_assets/textures/editor_plus.sass";
    static constexpr const char* ContextTexture = "/engine_assets/textures/editor_context.sass";

    static ecs::Id CreateWidget(const ecs::Id& scene, const ecs::Id& parent, const Anchors& anchors)
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id widget = world->CreateEntity(scene, "Shader Outline Widget");
        world->AddComponent<RectTransformComponent>(widget)->anchors = anchors;
        world->AddComponent<WidgetComponent>(widget);
        world->AddChild(parent, widget);
        return widget;
    }

    static RectTransformComponent& GetRect(const ecs::Id& entity)
    {
        return *Application::Get()->GetWorld()->GetComponent<RectTransformComponent>(entity);
    }

    static void SetImage(const ecs::Id& entity, const char* material)
    {
        auto world = Application::Get()->GetWorld();
        world->AddComponent<ImageComponent>(entity)->materialInstance = std::make_shared<render::MaterialInstance>(material);
    }

    static ecs::Id CreateBox(const ecs::Id& scene, const ecs::Id& parent, const float spacing)
    {
        const ecs::Id box = CreateWidget(scene, parent, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        Application::Get()->GetWorld()->AddComponent<VerticalBoxComponent>(box)->spacing = spacing;
        return box;
    }

    static ecs::Id AddText(const ecs::Id& scene, const ecs::Id& parent, const std::string& label,
                           const Anchors& anchors, const int fontSize = FontSize)
    {
        const ecs::Id entity = CreateWidget(scene, parent, anchors);
        auto* text = Application::Get()->GetWorld()->AddComponent<TextComponent>(entity);
        text->font = FontPath;
        text->fontSize = fontSize;
        text->wrap = se::ui::text::WrapMode::Crop;
        text->text = label;
        return entity;
    }

    static ecs::Id AddEditableText(const ecs::Id& scene, const ecs::Id& parent, std::function<void(const std::string&)> onCommitted)
    {
        auto world = Application::Get()->GetWorld();
        const auto field = se::ui::util::CreateEditableText(world, FontPath, FontSize, scene);
        field.text->wrap = se::ui::text::WrapMode::Crop;
        field.text->onComitted.Subscribe(std::move(onCommitted));
        world->AddComponent<RectTransformComponent>(field.entity)->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddChild(parent, field.entity);
        return field.entity;
    }

    static void AddIconButton(const ecs::Id& entity, const char* texture, std::function<void()> onClick)
    {
        auto* button = Application::Get()->GetWorld()->AddComponent<ButtonComponent>(entity);
        button->image = texture;
        button->hoveredImage = texture;
        button->pressedImage = texture;
        button->onReleased.Subscribe([onClick = std::move(onClick)](input::MouseButton, bool)
        {
            onClick();
        });
    }

    static ecs::Id AddProperty(const ecs::Id& scene, const ecs::Id& parent, const std::string& title)
    {
        const ecs::Id row = CreateWidget(scene, parent, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        AddText(scene, row, title, { .left = 0.f, .right = 0.3f, .top = 0.f, .bottom = 1.f });
        return row;
    }

    static ecs::Id AddStringField(const ecs::Id& scene, const ecs::Id& parent, std::function<void(const std::string&)> onCommitted)
    {
        const auto font = asset::AssetManager::Get()->GetAsset<asset::Font>(FontPath);
        const ecs::Id field = CreateWidget(scene, parent, { .left = 0.35f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        GetRect(field).maxY = font->GetLineHeight(FontSize) + 4.f + BorderSize * 2.f + 0.5f;
        SetImage(field, LightMaterial);

        const ecs::Id inner = CreateWidget(scene, field, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f });
        auto& innerRect = GetRect(inner);
        innerRect.minX = innerRect.maxX = innerRect.minY = innerRect.maxY = BorderSize;
        SetImage(inner, DarkMaterial);

        const ecs::Id text = AddEditableText(scene, inner, std::move(onCommitted));
        auto& textRect = GetRect(text);
        textRect.minX = textRect.maxX = textRect.minY = 2.f;
        return text;
    }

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
        m_ConstantSection = CreateSection(list, "Global Constants", guarded([this]() { m_Graph->AddConstant(); }));
        m_FunctionSection = CreateSection(list, "Functions", guarded([this]() { m_Graph->AddFunction(); }));
    }

    void ShaderOutlineWindow::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Window);
        m_Alive.reset();
        m_Constants.clear();
        m_ConstantRows.clear();
        m_NoConstants = {};
        m_Functions.clear();
        m_FunctionRows.clear();
        m_Renaming.reset();
    }

    ShaderOutlineWindow::Section ShaderOutlineWindow::CreateSection(const ecs::Id& parent, const std::string& title,
                                                                    std::function<void()> onAdd)
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        ecs::Id titleContainer = {};
        ecs::Id contents = {};
        CollapsingHeaderComponent* header = nullptr;
        const ecs::Id entity = se::ui::util::CreateCollapsingHeader(world, title, titleContainer, contents, &header, false, true, scene);
        world->AddChild(parent, entity);
        AddText(scene, titleContainer, title, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f });

        const ecs::Id content = CreateBox(scene, contents, 10.f);
        GetRect(content).minX = 5.f;

        const ecs::Id background = CreateWidget(scene, content, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        GetRect(background).minX = GetRect(background).maxX = 5.f;
        SetImage(background, ContainerMaterial);
        const ecs::Id list = CreateBox(scene, background, 5.f);

        const ecs::Id buttonRow = CreateWidget(scene, list, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        const ecs::Id button = CreateWidget(scene, buttonRow, { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        GetRect(button).minX = 15.f;
        GetRect(button).maxY = 15.f;
        AddIconButton(button, PlusTexture, std::move(onAdd));

        return { entity, list };
    }

    ShaderOutlineWindow::ConstantRow ShaderOutlineWindow::AddConstantRow(const size_t index, const bool collapsed)
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        const ecs::Id element = CreateWidget(scene, m_ConstantSection.list, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f });
        GetRect(element).minX = 2.f;
        GetRect(element).maxX = 15.f;

        ecs::Id titleContainer = {};
        ecs::Id contents = {};
        CollapsingHeaderComponent* header = nullptr;
        const ecs::Id entity = se::ui::util::CreateCollapsingHeader(world, "Constant", titleContainer, contents, &header, collapsed, false, scene);
        GetRect(entity).anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddChild(element, entity);
        const ecs::Id title = AddText(scene, titleContainer, "", { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f });

        const ecs::Id context = CreateWidget(scene, titleContainer, { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        auto& contextRect = GetRect(context);
        contextRect.minX = 18.f;
        contextRect.maxX = 2.f;
        contextRect.minY = 2.f;
        contextRect.maxY = 18.f;
        AddIconButton(context, ContextTexture, [this, alive = std::weak_ptr(m_Alive), index]()
        {
            if (alive.expired())
            {
                return;
            }
            const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
            se::ui::util::ContextMenuParams params = {
                .fontSize = FontSize,
                .minWidth = 200,
                .mousePos = { input->mouseX, input->mouseY },
                .scene = m_Editor->GetEditorScene()
            };
            params.AddOption("Delete", [this, alive, index]()
            {
                if (!alive.expired())
                {
                    m_Graph->RemoveConstant(index);
                }
            });
            se::ui::util::CreateContextMenu(params);
        });

        const ecs::Id content = CreateBox(scene, contents, 10.f);
        GetRect(content).minX = 5.f;

        const auto commit = [this, alive = std::weak_ptr(m_Alive), index](std::string Constant::* member)
        {
            return [this, alive, index, member](const std::string& text)
            {
                if (!alive.expired())
                {
                    CommitConstant(index, member, text);
                }
            };
        };

        const ecs::Id name = AddStringField(scene, AddProperty(scene, content, "name"), commit(&Constant::name));

        const ecs::Id typeRow = AddProperty(scene, content, "type");
        const std::vector<std::string> types = { "int", "float", "vec2", "vec3", "vec4", "mat3", "mat4" };
        const auto selected = std::ranges::find(types, m_Constants[index].type);
        se::ui::util::ComboBoxParams comboParams = {
            .fontSize = FontSize,
            .options = types,
            .onItemSelected = [commitType = commit(&Constant::type), types](const int item) { commitType(types[item]); },
            .selectedIndex = selected == types.end() ? 0 : static_cast<int>(selected - types.begin()),
            .scene = scene
        };
        const auto combo = se::ui::util::CreateComboBox(comboParams);
        combo.rectTransform->anchors = { .left = 0.35f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        world->AddChild(typeRow, combo.id);

        const ecs::Id value = AddStringField(scene, AddProperty(scene, content, "value"), commit(&Constant::value));

        return { element, entity, title, name, value };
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

    void ShaderOutlineWindow::CommitConstant(const size_t index, std::string Constant::* member, const std::string& text)
    {
        const auto& constants = m_Graph->GetConstants();
        if (index >= constants.size())
        {
            return;
        }
        Constant edited = { constants[index].type, constants[index].name, constants[index].value };
        edited.*member = text;

        asset::shader::graph::ShaderGraphConstant constant = {};
        constant.type = edited.type;
        constant.name = edited.name;
        constant.value = edited.value;
        m_Graph->SetConstant(index, constant);
        m_Constants.clear();
    }

    void ShaderOutlineWindow::ShowFunctionMenu(const size_t index)
    {
        const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
        se::ui::util::ContextMenuParams params = {
            .fontSize = FontSize,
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

    void ShaderOutlineWindow::ClickFunction(const size_t index)
    {
        const auto now = time::Now();
        if (index == m_LastClicked && now - m_LastClickTime < 400 && index < m_Functions.size())
        {
            m_Graph->OpenFunction(index == 0 ? std::string{} : m_Functions[index]);
        }
        m_LastClicked = index;
        m_LastClickTime = now;
    }

    void ShaderOutlineWindow::Invalidate(const Section& section)
    {
        auto world = Application::Get()->GetWorld();
        auto* header = world->GetComponent<CollapsingHeaderComponent>(section.header);
        if (header->collapsed)
        {
            header->lastCollapsed = false;
        }
        se::ui::util::InvalidateParent(section.list, nullptr);
    }

    void ShaderOutlineWindow::RefreshConstants()
    {
        std::vector<Constant> constants = {};
        for (const auto& constant : m_Graph->GetConstants())
        {
            constants.push_back({ constant.type, constant.name, constant.value });
        }
        const bool empty = constants.empty();
        if (constants == m_Constants && constants.size() == m_ConstantRows.size() && empty == (m_NoConstants != ecs::InvalidEntity))
        {
            return;
        }

        auto world = Application::Get()->GetWorld();
        const bool resized = constants.size() != m_ConstantRows.size();
        const bool retyped = !resized && !std::ranges::equal(constants, m_Constants, {}, &Constant::type, &Constant::type);
        const std::vector<Constant> previous = std::exchange(m_Constants, std::move(constants));
        bool rebuilt = false;
        if (resized || retyped)
        {
            std::vector<bool> collapsed(m_Constants.size(), true);
            for (size_t i = 0; i < m_Constants.size(); ++i)
            {
                const auto old = resized
                    ? static_cast<size_t>(std::ranges::find(previous, m_Constants[i].name, &Constant::name) - previous.begin())
                    : i;
                if (old < m_ConstantRows.size())
                {
                    collapsed[i] = world->GetComponent<CollapsingHeaderComponent>(m_ConstantRows[old].header)->collapsed;
                }
            }
            for (const auto& row : m_ConstantRows)
            {
                world->DestroyEntity(row.element);
            }
            m_ConstantRows.clear();
            for (size_t i = 0; i < m_Constants.size(); ++i)
            {
                m_ConstantRows.push_back(AddConstantRow(i, collapsed[i]));
            }
            rebuilt = true;
        }
        if (empty && m_NoConstants == ecs::InvalidEntity)
        {
            m_NoConstants = AddText(m_Editor->GetEditorScene(), m_ConstantSection.list, "empty.",
                                    { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f }, 16);
            GetRect(m_NoConstants).minX = 2.f;
            GetRect(m_NoConstants).maxY = 22.f;
            rebuilt = true;
        }
        else if (!empty && m_NoConstants != ecs::InvalidEntity)
        {
            world->DestroyEntity(m_NoConstants);
            m_NoConstants = {};
        }
        for (size_t i = 0; i < m_Constants.size(); ++i)
        {
            world->GetComponent<TextComponent>(m_ConstantRows[i].title)->text = m_Constants[i].name;
            world->GetComponent<EditableTextComponent>(m_ConstantRows[i].name)->text = m_Constants[i].name;
            world->GetComponent<EditableTextComponent>(m_ConstantRows[i].value)->text = m_Constants[i].value;
        }
        if (rebuilt)
        {
            Invalidate(m_ConstantSection);
        }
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
                    ClickFunction(i);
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
        RefreshConstants();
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
