#include "ShaderVariablesPanel.h"

#include "properties/PropertyEditor.h"

#include "GraphShaderEditorWindow.h"
#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "editor/ui/util/ButtonUtil.h"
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

    using util::AddIconButton;
    using util::AddText;
    using util::CreateBox;
    using util::CreateWidget;
    using util::GetRect;
    using util::Invalidate;
    using util::SetImage;

    static constexpr float BorderSize = 2.f;
    static constexpr const char* DarkMaterial = "/engine_assets/materials/editor_darkbg.sass";
    static constexpr const char* CheckedTexture = "/engine_assets/textures/checkbox_checked.sass";
    static constexpr const char* UncheckedTexture = "/engine_assets/textures/checkbox_unchecked.sass";
    static constexpr const char* ContextTexture = "/engine_assets/textures/editor_context.sass";

    static ecs::Id AddProperty(const ecs::Id& scene, const ecs::Id& parent, const std::string& title)
    {
        const ecs::Id row = CreateWidget(scene, parent, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
        const ecs::Id label = AddText(scene, row, title, { .left = 0.f, .right = properties::PropertyValueAnchor - properties::PropertyLabelGap, .top = 0.f, .bottom = 1.f });
        GetRect(label).minY = properties::PropertyTextOffset;
        return row;
    }

    static ecs::Id AddStringField(const ecs::Id& scene, const ecs::Id& parent, std::function<void(const std::string&)> onCommitted)
    {
        const auto font = asset::AssetManager::Get()->GetAsset<asset::Font>(style::FontPath);
        const ecs::Id field = CreateWidget(scene, parent, { .left = properties::PropertyValueAnchor, .right = 1.f, .top = 0.f, .bottom = 0.f });
        GetRect(field).maxY = font->GetLineHeight(style::FontSize) + 4.f + BorderSize * 2.f + 0.5f;
        SetImage(field, DarkMaterial);

        const ecs::Id inner = CreateWidget(scene, field, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f });
        auto& innerRect = GetRect(inner);
        innerRect.minX = innerRect.maxX = innerRect.minY = innerRect.maxY = BorderSize;
        SetImage(inner, DarkMaterial);

        const ecs::Id text = util::AddEditableText(scene, inner, std::move(onCommitted));
        auto& textRect = GetRect(text);
        textRect.minX = 3.f;
        textRect.maxX = textRect.minY = 2.f;
        return text;
    }

    void ShaderVariablesPanel::ConstructUI(const ecs::Id& parent)
    {
        const ecs::Id scene = m_Editor->GetEditorScene();
        m_Alive = std::make_shared<bool>(true);
        m_Root = CreateBox(scene, parent, 5.f);

        const auto add = [this, alive = std::weak_ptr(m_Alive)]()
        {
            if (!alive.expired())
            {
                m_Graph->AddConstant();
            }
        };
        m_LocalSection = util::CreateSection(scene, m_Root, "Local Variables", {});
        m_ConstantSection = util::CreateSection(scene, m_Root, "Global Constants", add);
        m_DeclarationsStale = true;
        m_LocalsStale = true;
    }

    void ShaderVariablesPanel::DestroyUI()
    {
        Application::Get()->GetWorld()->DestroyEntity(m_Root);
        m_Alive.reset();
        m_Constants.clear();
        m_ConstantRows.clear();
        m_NoConstants = {};
        m_Scopes.clear();
        m_Locals.clear();
        m_Declarations.clear();
        m_DeclarationLists.clear();
    }

    void ShaderVariablesPanel::Update()
    {
        RefreshConstants();
        RefreshDeclarations();
        RefreshLocals();
    }

    ShaderVariablesPanel::ConstantRow ShaderVariablesPanel::AddConstantRow(const size_t index, const bool collapsed)
    {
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
        return AddVariableRow(m_ConstantSection.list, m_Constants[index], collapsed, {
            .name = commit(&Constant::name),
            .type = commit(&Constant::type),
            .value = commit(&Constant::value),
            .remove = [this, alive = std::weak_ptr(m_Alive), index]()
            {
                if (!alive.expired())
                {
                    m_Graph->RemoveConstant(index);
                }
            }
        });
    }

    ShaderVariablesPanel::ConstantRow ShaderVariablesPanel::AddVariableRow(const ecs::Id& list, const Constant& variable,
                                                                         const bool collapsed, RowActions actions)
    {
        auto world = Application::Get()->GetWorld();
        const ecs::Id scene = m_Editor->GetEditorScene();

        const ecs::Id element = CreateWidget(scene, list, { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f });
        GetRect(element).minX = 2.f;
        GetRect(element).maxX = 15.f;

        ecs::Id titleContainer = {};
        ecs::Id contents = {};
        CollapsingHeaderComponent* header = nullptr;
        const ecs::Id entity = se::ui::util::CreateCollapsingHeader(world, "Variable", titleContainer, contents, &header, collapsed, false, scene);
        GetRect(entity).anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        world->AddChild(element, entity);
        const ecs::Id title = AddText(scene, titleContainer, "", { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f });

        if (actions.remove)
        {
            const ecs::Id context = CreateWidget(scene, titleContainer, { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 0.f });
            auto& contextRect = GetRect(context);
            contextRect.minX = 18.f;
            contextRect.maxX = 2.f;
            contextRect.minY = 2.f;
            contextRect.maxY = 18.f;
            AddIconButton(context, ContextTexture, [this, alive = std::weak_ptr(m_Alive), remove = actions.remove]()
            {
                if (alive.expired())
                {
                    return;
                }
                const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
                se::ui::util::ContextMenuParams params = {
                    .fontSize = style::FontSize,
                    .minWidth = 200,
                    .mousePos = { input->mouseX, input->mouseY },
                    .scene = m_Editor->GetEditorScene()
                };
                params.AddOption("Delete", remove);
                se::ui::util::CreateContextMenu(params);
            });
        }

        const ecs::Id content = CreateBox(scene, contents, 10.f);
        GetRect(content).minX = 5.f;

        const ecs::Id name = AddStringField(scene, AddProperty(scene, content, "name"), std::move(actions.name));

        const ecs::Id typeRow = AddProperty(scene, content, "type");
        std::vector<std::string> types = actions.types.empty()
            ? std::vector<std::string>{ "int", "float", "vec2", "vec3", "vec4", "mat3", "mat4" }
            : actions.types;
        if (!std::ranges::contains(types, variable.type))
        {
            types.push_back(variable.type);
        }
        const auto selected = std::ranges::find(types, variable.type);
        se::ui::util::ComboBoxParams comboParams = {
            .fontSize = style::FontSize,
            .options = types,
            .onItemSelected = [commitType = std::move(actions.type), types](const int item) { commitType(types[item]); },
            .selectedIndex = static_cast<int>(selected - types.begin()),
            .scene = scene,
            .minHeight = properties::PropertyRowHeight
        };
        const auto combo = se::ui::util::CreateComboBox(comboParams);
        combo.rectTransform->anchors = { .left = properties::PropertyValueAnchor, .right = 1.f, .top = 0.f, .bottom = 0.f };
        world->AddChild(typeRow, combo.id);

        ecs::Id value = {};
        if (actions.value)
        {
            value = AddStringField(scene, AddProperty(scene, content, actions.valueLabel), std::move(actions.value));
        }
        else if (!variable.value.empty())
        {
            const ecs::Id text = AddText(scene, AddProperty(scene, content, "value"), variable.value, { .left = properties::PropertyValueAnchor, .right = 1.f, .top = 0.f, .bottom = 1.f });
            GetRect(text).minY = properties::PropertyTextOffset;
        }

        for (auto& toggle : actions.toggles)
        {
            const ecs::Id row = AddProperty(scene, content, toggle.label);
            const ecs::Id box = CreateWidget(scene, row, { .left = properties::PropertyValueAnchor, .right = properties::PropertyValueAnchor, .top = 0.f, .bottom = 0.f });
            GetRect(box).maxX = 18.f;
            GetRect(box).maxY = 18.f;
            AddIconButton(box, toggle.checked ? CheckedTexture : UncheckedTexture, std::move(toggle.toggle));
        }

        return { element, entity, title, name, value };
    }

    void ShaderVariablesPanel::RefreshLocals()
    {
        auto scopes = m_Graph->GetLocalScopes();
        if (!m_LocalsStale && scopes == m_Scopes)
        {
            return;
        }

        auto world = Application::Get()->GetWorld();
        std::map<std::pair<int, std::string>, bool> collapsedScopes = {};
        std::map<int, bool> collapsedRows = {};
        for (size_t i = 0; i < m_Locals.size(); ++i)
        {
            collapsedScopes[{ m_Scopes[i].container, m_Scopes[i].section }] =
                world->GetComponent<CollapsingHeaderComponent>(m_Locals[i].section.header)->collapsed;
            for (const auto& [id, row] : m_Locals[i].rows)
            {
                collapsedRows[id] = world->GetComponent<CollapsingHeaderComponent>(row.header)->collapsed;
            }
        }
        for (const auto& list : m_Locals)
        {
            world->DestroyEntity(list.section.header);
        }
        m_Locals.clear();
        m_Scopes = std::move(scopes);
        m_LocalsStale = false;

        const auto alive = std::weak_ptr(m_Alive);
        for (const auto& scope : m_Scopes)
        {
            LocalList local = {};
            local.section = util::CreateSection(m_Editor->GetEditorScene(), m_LocalSection.list, scope.title,
                                          [this, alive, container = scope.container, section = scope.section]()
            {
                if (!alive.expired())
                {
                    m_Graph->AddLocal(container, section);
                }
            });
            if (const auto it = collapsedScopes.find({ scope.container, scope.section }); it != collapsedScopes.end())
            {
                world->GetComponent<CollapsingHeaderComponent>(local.section.header)->collapsed = it->second;
            }

            for (const auto& variable : scope.variables)
            {
                const auto commit = [this, alive, id = variable.id](const util::LocalField field)
                {
                    return [this, alive, id, field](const std::string& text)
                    {
                        if (!alive.expired())
                        {
                            m_Graph->SetLocal(id, field, text);
                            m_LocalsStale = true;
                        }
                    };
                };
                RowActions actions = { .name = commit(util::LocalField::Name), .type = commit(util::LocalField::Type) };
                actions.value = commit(util::LocalField::Value);
                actions.remove = [this, alive, id = variable.id]()
                {
                    if (!alive.expired())
                    {
                        m_Graph->RemoveLocal(id);
                    }
                };
                const auto collapsed = collapsedRows.find(variable.id);
                const auto row = AddVariableRow(local.section.list, { variable.type, variable.name, variable.value },
                                                collapsed == collapsedRows.end() || collapsed->second, std::move(actions));
                world->GetComponent<TextComponent>(row.title)->text = variable.name;
                world->GetComponent<EditableTextComponent>(row.name)->text = variable.name;
                world->GetComponent<EditableTextComponent>(row.value)->text = variable.value;
                local.rows.emplace_back(variable.id, row);
            }
            if (scope.variables.empty())
            {
                const ecs::Id none = AddText(m_Editor->GetEditorScene(), local.section.list, "empty.",
                                             { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f }, 16);
                GetRect(none).minX = 2.f;
                GetRect(none).maxY = 22.f;
            }
            m_Locals.push_back(std::move(local));
        }

        for (const auto& list : m_Locals)
        {
            Invalidate(list.section);
        }
        Invalidate(m_LocalSection);
    }

    void ShaderVariablesPanel::RefreshDeclarations()
    {
        auto declarations = m_Graph->GetDeclarations();
        if (!m_DeclarationsStale && declarations == m_Declarations)
        {
            return;
        }

        auto world = Application::Get()->GetWorld();
        std::vector<bool> collapsedLists = {};
        std::set<std::string> expanded = {};
        size_t shown = 0;
        for (const auto& list : m_DeclarationLists)
        {
            collapsedLists.push_back(world->GetComponent<CollapsingHeaderComponent>(list.section.header)->collapsed);
            for (const auto& [index, row] : list.rows)
            {
                if (!world->GetComponent<CollapsingHeaderComponent>(row.header)->collapsed)
                {
                    expanded.insert(m_DeclarationRows[shown]);
                }
                ++shown;
            }
        }
        for (const auto& list : m_DeclarationLists)
        {
            world->DestroyEntity(list.section.header);
        }
        m_DeclarationLists.clear();
        m_DeclarationRows.clear();
        m_Declarations = std::move(declarations);
        m_DeclarationsStale = false;

        const auto alive = std::weak_ptr(m_Alive);
        for (const bool setting : { false, true })
        {
            LocalList group = {};
            group.section = util::CreateSection(m_Editor->GetEditorScene(), m_Root, setting ? "Settings" : "Uniforms", [this, alive, setting]()
            {
                if (!alive.expired())
                {
                    m_Graph->AddDeclaration(setting);
                }
            });
            if (m_DeclarationLists.size() < collapsedLists.size())
            {
                world->GetComponent<CollapsingHeaderComponent>(group.section.header)->collapsed = collapsedLists[m_DeclarationLists.size()];
            }

            for (const auto& declaration : m_Declarations)
            {
                if (declaration.setting != setting)
                {
                    continue;
                }
                const auto commit = [this, alive, setting, name = declaration.name](const util::DeclarationField field)
                {
                    return [this, alive, setting, name, field](const std::string& value)
                    {
                        if (!alive.expired())
                        {
                            m_Graph->SetDeclaration(setting, name, field, value);
                            m_DeclarationsStale = true;
                        }
                    };
                };
                const auto flag = [&](const std::string& label)
                {
                    const bool checked = declaration.flags == label;
                    return RowToggle{ label, checked, [set = commit(util::DeclarationField::Flags), label, checked]()
                    {
                        set(checked ? "" : label);
                    } };
                };
                RowActions actions = {
                    .name = commit(util::DeclarationField::Name),
                    .type = commit(util::DeclarationField::Type),
                    .types = declaration.types,
                    .valueLabel = "size",
                    .toggles = { flag("internal") }
                };
                if (!setting)
                {
                    actions.toggles.push_back(flag("shared"));
                }
                if (!declaration.size.empty())
                {
                    actions.value = commit(util::DeclarationField::Size);
                }
                actions.remove = [this, alive, setting, name = declaration.name]()
                {
                    if (!alive.expired())
                    {
                        m_Graph->RemoveDeclaration(setting, name);
                    }
                };
                const std::string key = (setting ? "s " : "u ") + declaration.name;
                const auto row = AddVariableRow(group.section.list, { declaration.type, declaration.name, declaration.size },
                                                !expanded.contains(key), std::move(actions));
                world->GetComponent<TextComponent>(row.title)->text = declaration.name;
                world->GetComponent<EditableTextComponent>(row.name)->text = declaration.name;
                if (!declaration.size.empty())
                {
                    world->GetComponent<EditableTextComponent>(row.value)->text = declaration.size;
                }
                m_DeclarationRows.push_back(key);
                group.rows.emplace_back(static_cast<int>(group.rows.size()), row);
            }
            if (group.rows.empty())
            {
                const ecs::Id none = AddText(m_Editor->GetEditorScene(), group.section.list, "empty.",
                                             { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f }, 16);
                GetRect(none).minX = 2.f;
                GetRect(none).maxY = 22.f;
            }
            m_DeclarationLists.push_back(std::move(group));
        }

        for (const auto& list : m_DeclarationLists)
        {
            Invalidate(list.section);
        }
    }

    void ShaderVariablesPanel::CommitConstant(const size_t index, std::string Constant::* member, const std::string& text)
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

    void ShaderVariablesPanel::RefreshConstants()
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
}
