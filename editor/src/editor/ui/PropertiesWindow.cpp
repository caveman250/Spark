#include "PropertiesWindow.h"

#include "engine/Application.h"
#include "engine/ecs/components/RootComponent.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ui/util/RectTransformUtil.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/TitleBarComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/WindowComponent.h"
#include "engine/ui/util/ScrollBoxUtil.h"
#include "engine/ui/util/WindowUtil.h"
#include "properties/util/PropertyUtil.h"
#include "properties/PropertyGroupEditor.h"
#include "editor/Editor.h"

namespace se::editor::ui
{
    void PropertiesWindow::Update()
    {
        if (!m_Valid)
        {
            return;
        }

        ToolWindow::Update();

        if (m_OpenComponentPickerRequested)
        {
            m_OpenComponentPickerRequested = false;
            OpenComponentPicker();
        }

        if (const auto picked = UpdateSearchPopup(m_ComponentPicker))
        {
            AddPickedComponent(*picked);
        }

        if (std::holds_alternative<ecs::Id>(m_Target) && GetTargetComponents() != m_TargetComponents)
        {
            RebuildProperties();
            return;
        }

        for (const auto& editor: m_PropertyEditors)
        {
            editor->Update();
        }

        auto* world = Application::Get()->GetWorld();
        if (m_AppliedRect && world->IsAlive(m_RectEntity))
        {
            auto* rect = world->GetComponent<se::ui::components::RectTransformComponent>(m_RectEntity);
            if (rect && !se::ui::util::CompareRectTransforms(*rect, *m_AppliedRect))
            {
                rect->needsLayout = true;
                se::ui::util::InvalidateParent(m_RectEntity, nullptr);
                m_AppliedRect = *rect;
            }
        }

        for (auto& [id, replicated] : m_ReplicatedValues)
        {
            if (replicated.value == replicated.applied || !world->IsAlive(replicated.entity))
            {
                continue;
            }

            if (replicated.value)
            {
                bits::SetFlag(*replicated.entity.flags, ecs::IdFlags::Replicated);
            }
            else
            {
                bits::UnsetFlag(*replicated.entity.flags, ecs::IdFlags::Replicated);
            }
            replicated.applied = replicated.value;
        }
    }

    void PropertiesWindow::SetTarget(PropertiesTarget target)
    {
        m_Target = std::move(target);
        RebuildProperties();
    }

    std::vector<const void*> PropertiesWindow::GetTargetComponents() const
    {
        std::vector<const void*> ret = {};
        const auto* entity = std::get_if<ecs::Id>(&m_Target);
        auto* world = Application::Get()->GetWorld();
        if (entity && world->IsAlive(*entity))
        {
            for (const auto& component : world->m_EntityRecords.at(*entity).archetype->typeVector)
            {
                ret.push_back(world->GetComponent(*entity, component));
            }
        }
        return ret;
    }

    void PropertiesWindow::AddPropertyList(const PropertyList& list)
    {
        auto* world = Application::Get()->GetWorld();
        auto group = std::make_shared<properties::PropertyGroupEditor>();
        group->ConstructUI({
            .name = list.title,
            .anchors = { 0.f, 1.f, 0.f, 0.f },
            .collapsed = false,
            .withBackground = true,
            .constructTitle = true
        });
        world->AddChild(m_ScrollBoxContent, group->GetWidgetId());
        for (const auto& params : list.properties)
        {
            if (const auto propEditor = properties::CreatePropertyEditor(params))
            {
                group->AddEditor(propEditor);
            }
        }
        m_PropertyEditors.push_back(group);
    }

    void PropertiesWindow::ConstructUI()
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        se::ui::components::RectTransformComponent *windowTransform;
        se::ui::components::WindowComponent *windowComp;
        se::ui::components::TitleBarComponent *titleBarComp;
        ecs::Id contentArea;
        ecs::Id titleArea;
        m_Window = ::se::ui::util::CreateWindow(&windowTransform,
                                                &windowComp,
                                                &titleBarComp,
                                                contentArea,
                                                titleArea,
                                                "Properties",
                                                editor->GetEditorScene(),
                                                m_OnClose);
        windowTransform->anchors = {0.f, 0.f, 0.f, 0.f};
        windowTransform->minX = 860;
        windowTransform->maxX = 1260;
        windowTransform->minY = 20;
        windowTransform->maxY = 700;

        auto scrollBox = ::se::ui::util::CreateScrollBox(editor->GetEditorScene());
        world->AddChild(contentArea, scrollBox.scrollBoxEntity);

        m_ScrollBoxContent = world->CreateEntity("Vertical Box");
        auto verticalBox = world->AddComponent<se::ui::components::VerticalBoxComponent>(m_ScrollBoxContent);
        verticalBox->spacing = 5;
        world->AddComponent<se::ui::components::WidgetComponent>(m_ScrollBoxContent);
        auto verticalBoxTransform = world->AddComponent<se::ui::components::RectTransformComponent>(m_ScrollBoxContent);
        verticalBoxTransform->anchors = { 0.f, 1.f, 0.f, 0.f };

        const auto createBox = [&](const ecs::Id& parent)
        {
            const ecs::Id box = world->CreateEntity("Vertical Box");
            world->AddComponent<se::ui::components::VerticalBoxComponent>(box)->spacing = 5;
            world->AddComponent<se::ui::components::WidgetComponent>(box);
            world->AddComponent<se::ui::components::RectTransformComponent>(box)->anchors = { 0.f, 1.f, 0.f, 0.f };
            world->AddChild(parent, box);
            return box;
        };
        const ecs::Id scrolled = createBox(scrollBox.scrollViewEntity);
        auto* scrolledBox = world->GetComponent<se::ui::components::VerticalBoxComponent>(scrolled);
        scrolledBox->paddingLeft = 2;
        scrolledBox->paddingRight = 15;
        world->AddChild(scrolled, m_ScrollBoxContent);
        m_Footer = createBox(scrolled);

        m_Valid = true;
    }

    void PropertiesWindow::DestroyUI()
    {
        if (m_Valid)
        {
            m_Valid = false;
            m_PropertyEditors.clear();
            Application::Get()->GetWorld()->DestroyEntity(m_Window);
        }
    }

    void PropertiesWindow::RebuildProperties()
    {
        if (m_Valid)
        {
            auto world = Application::Get()->GetWorld();
            for (const auto &child: world->GetChildren(m_ScrollBoxContent))
            {
                world->DestroyEntity(child);
            }
            m_PropertyEditors.clear();
            m_RectEntity = ecs::InvalidEntity;

            auto scrollBoxTransform = world->GetComponent<se::ui::components::RectTransformComponent>(
                    m_ScrollBoxContent);

            const ecs::Id& selectedEntity = m_Editor->GetSelectedEntity();
            reflect::ObjectBase* selectedSingletonComp = m_Editor->GetSelectedSingletonComponent();
            const auto& selectedAsset = m_Editor->GetSelectedAsset();

            m_TargetComponents = GetTargetComponents();
            if (const auto* entity = std::get_if<ecs::Id>(&m_Target))
            {
                if (world->IsAlive(*entity))
                {
                    AddEntityProperties(*entity, world, "/engine_assets/fonts/CascadiaCode.sass");
                }
            }
            else if (const auto* asset = std::get_if<std::shared_ptr<asset::Asset>>(&m_Target))
            {
                AddAssetProperties(*asset, world, "/engine_assets/fonts/CascadiaCode.sass");
            }
            else if (const auto* list = std::get_if<PropertyList>(&m_Target))
            {
                AddPropertyList(*list);
            }
            else if (m_Editor->GetSelectedEntities().size() > 1)
            {
                const auto textEntity = world->CreateEntity(m_Editor->GetEditorScene(), "Text");
                auto text = world->AddComponent<se::ui::components::TextComponent>(textEntity);
                text->font = "/engine_assets/fonts/CascadiaCode.sass";
                text->fontSize = 14;
                text->text = "Multiple entities selected";
                world->AddComponent<se::ui::components::RectTransformComponent>(textEntity);
                world->AddComponent<se::ui::components::WidgetComponent>(textEntity);
                world->AddChild(m_ScrollBoxContent, textEntity);
            }
            else if (selectedEntity)
            {
                AddEntityProperties(selectedEntity, world, "/engine_assets/fonts/CascadiaCode.sass");
            }
            else if (selectedSingletonComp)
            {
                AddSingletonComponentProperties(selectedSingletonComp);
            }
            else if (selectedAsset)
            {
                AddAssetProperties(selectedAsset, world, "/engine_assets/fonts/CascadiaCode.sass");
            }

            scrollBoxTransform->needsLayout = true;
            se::ui::util::InvalidateParent(m_ScrollBoxContent, nullptr);
        }
    }

    void PropertiesWindow::AddEntityProperties(const ecs::Id& entity,
                                               ecs::World* world,
                                               const asset::AssetReference<asset::Font>& font)
    {
        auto editor = Application::Get()->GetEditor();

        m_RectEntity = entity;
        m_AppliedRect.reset();
        if (const auto* rect = world->GetComponent<se::ui::components::RectTransformComponent>(entity))
        {
            m_AppliedRect = *rect;
        }

        const auto &selectedEntityRecord = world->m_EntityRecords.at(entity);
        {
            auto textEntity = world->CreateEntity(editor->GetEditorScene(), "Text");
            auto text = world->AddComponent<se::ui::components::TextComponent>(textEntity);
            text->font = font;
            text->fontSize = 18;
            text->text = *entity.name;
            world->AddComponent<se::ui::components::RectTransformComponent>(textEntity);
            world->AddComponent<se::ui::components::WidgetComponent>(textEntity);
            world->AddChild(m_ScrollBoxContent, textEntity);
        }

        bool isPrefabReference = bits::GetFlag(*entity.flags, ecs::IdFlags::PrefabEntity) && !m_Editor->GetModeManager().IsEditingPrefab();

        // Only prefab roots are replicated, and instances take the setting from the prefab.
        if (m_Editor->GetModeManager().IsEditingPrefab() && world->HasComponent<ecs::components::RootComponent>(entity))
        {
            AddReplicatedProperty(entity, world);
        }

        for (auto component : selectedEntityRecord.archetype->typeVector)
        {
            if (isPrefabReference && component != ecs::components::TransformComponent::GetComponentId())
            {
                continue;
            }

            const auto &compRecord = world->m_ComponentRecords[component];
            auto compInstance = world->GetComponent(entity, component);
            properties::PropertyEditorParams params = {
                .name = compRecord.type->GetTypeName(compInstance),
                .type = compRecord.type,
                .value = compInstance,
                .anchors = {0.f, 1.f, 0.f, 0.f},
                .collapsed = false,
                .withBackground = true,
                .constructTitle = true,
                .contextOptions = {
                    { "Remove Component", [world, editor, entity, component]()
                        {
                            world->RemoveComponent(entity, component);
                            editor->RefreshProperties();
                        }
                    }
                },
                .entity = entity
            };
            if (auto propEditor = properties::CreatePropertyEditor(params))
            {
                world->AddChild(m_ScrollBoxContent, propEditor->GetWidgetId());
                m_PropertyEditors.push_back(propEditor);
            }
            else
            {
                auto propTextEntity = properties::util::CreateMissingPropertyEditorText(compRecord.type, 0.f, 0);
                world->AddChild(m_ScrollBoxContent, propTextEntity);
            }
        }

        {
            auto addComp = world->CreateEntity(editor->GetEditorScene(), "Add Component Button");
            auto rect = world->AddComponent<se::ui::components::RectTransformComponent>(addComp);
            rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
            world->AddComponent<se::ui::components::ImageComponent>(addComp);
            auto button = world->AddComponent<se::ui::components::ButtonComponent>(addComp);
            button->image = "/engine_assets/textures/editor_button.sass";
            button->hoveredImage = "/engine_assets/textures/editor_button_pressed.sass";
            button->pressedImage = "/engine_assets/textures/editor_button_hovered.sass";
            button->onReleased.Subscribe([this, entity](input::MouseButton btn, bool)
            {
                if (btn == input::MouseButton::Left)
                {
                    m_ComponentPickerEntity = entity;
                    m_OpenComponentPickerRequested = true;
                }
            });
            world->AddChild(m_ScrollBoxContent, addComp);

            auto textEntity = world->CreateEntity(editor->GetEditorScene(), "Text");
            auto text = world->AddComponent<se::ui::components::TextComponent>(textEntity);
            text->font = font;
            text->fontSize = 14;
            text->text = "Add Component";
            text->alignment = se::ui::text::Alignment::Center;
            auto textRect = world->AddComponent<se::ui::components::RectTransformComponent>(textEntity);
            textRect->minY = 4;
            textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
            world->AddComponent<se::ui::components::WidgetComponent>(textEntity);
            world->AddChild(addComp, textEntity);
        }
    }

    void PropertiesWindow::AddReplicatedProperty(const ecs::Id& entity, ecs::World* world)
    {
        auto& replicated = m_ReplicatedValues[entity.id];
        replicated.entity = entity;
        replicated.value = replicated.applied = entity.HasFlag(ecs::IdFlags::Replicated);

        properties::PropertyEditorParams params = {
            .name = "Replicated",
            .type = reflect::TypeResolver<bool>::Get(),
            .value = &replicated.value,
            .anchors = {0.f, 1.f, 0.f, 0.f},
            .collapsed = false,
            .withBackground = true,
            .constructTitle = true,
        };
        if (auto propEditor = properties::CreatePropertyEditor(params))
        {
            world->AddChild(m_ScrollBoxContent, propEditor->GetWidgetId());
            m_PropertyEditors.push_back(propEditor);
        }
    }

    void PropertiesWindow::OpenComponentPicker()
    {
        auto world = Application::Get()->GetWorld();
        std::vector<SearchPopupEntry> entries = {};
        for (const auto& [id, type] : world->GetAllComponentTypes())
        {
            if (!world->HasComponent(m_ComponentPickerEntity, id))
            {
                entries.push_back({ .label = type->name, .value = type->name });
            }
        }
        std::ranges::sort(entries, {}, &SearchPopupEntry::label);

        const auto* inputComp = world->GetSingletonComponent<input::InputComponent>();
        m_ComponentPicker = OpenSearchPopup(std::move(entries), { inputComp->mouseX, inputComp->mouseY });
    }

    void PropertiesWindow::AddPickedComponent(const std::string& typeName)
    {
        auto world = Application::Get()->GetWorld();
        if (!world->IsAlive(m_ComponentPickerEntity))
        {
            return;
        }

        for (const auto& [id, type] : world->GetAllComponentTypes())
        {
            if (type->name == typeName && !world->HasComponent(m_ComponentPickerEntity, id))
            {
                std::ignore = world->AddComponent(m_ComponentPickerEntity, id, type);
                world->ProcessAllPending();
                m_Editor->RefreshProperties();
                break;
            }
        }
    }

    void PropertiesWindow::AddFolderProperties(const std::string& path)
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        auto filePathEntity = world->CreateEntity(editor->GetEditorScene(), "File Path");
        auto filePathText = world->AddComponent<se::ui::components::TextComponent>(filePathEntity);
        filePathText->font = "/engine_assets/fonts/CascadiaCode.sass";
        filePathText->fontSize = 12;
        filePathText->text = path;
        world->AddComponent<se::ui::components::RectTransformComponent>(filePathEntity);
        world->AddComponent<se::ui::components::WidgetComponent>(filePathEntity);
        world->AddChild(m_ScrollBoxContent, filePathEntity);
    }

    void PropertiesWindow::AddSingletonComponentProperties(reflect::ObjectBase* selectedSingletonComp)
    {
        auto world = Application::Get()->GetWorld();
        auto reflectClass = static_cast<reflect::Class *>(selectedSingletonComp->GetReflectType());

        properties::PropertyEditorParams params = {
            .name = reflectClass->GetTypeName(selectedSingletonComp),
            .type = reflectClass,
            .value = selectedSingletonComp,
            .anchors = {0.f, 1.f, 0.f, 0.f},
            .collapsed = false,
            .withBackground = true,
            .constructTitle = true,
        };
        if (auto propEditor = properties::CreatePropertyEditor(params))
        {
            world->AddChild(m_ScrollBoxContent, propEditor->GetWidgetId());
            m_PropertyEditors.push_back(propEditor);
        }
        else
        {
            auto propTextEntity = properties::util::CreateMissingPropertyEditorText(reflectClass, 0.f, 0);
            world->AddChild(m_ScrollBoxContent, propTextEntity);
        }
    }

    void PropertiesWindow::AddAssetProperties(const std::shared_ptr<asset::Asset>& asset,
                                              ecs::World* world,
                                              const asset::AssetReference<asset::Font>& font)
    {
        auto editor = Application::Get()->GetEditor();

        auto reflectClass = static_cast<reflect::Class *>(asset->GetReflectType());

        auto filePathEntity = world->CreateEntity(editor->GetEditorScene(), "File Path");
        auto filePathText = world->AddComponent<se::ui::components::TextComponent>(filePathEntity);
        filePathText->font = font;
        filePathText->fontSize = 12;
        filePathText->text = asset->m_Path;
        world->AddComponent<se::ui::components::RectTransformComponent>(filePathEntity);
        world->AddComponent<se::ui::components::WidgetComponent>(filePathEntity);
        world->AddChild(m_ScrollBoxContent, filePathEntity);

        properties::PropertyEditorParams params = {
            .name = reflectClass->GetTypeName(asset.get()),
            .type = reflectClass,
            .value = asset.get(),
            .anchors = {0.f, 1.f, 0.f, 0.f},
            .collapsed = false,
            .withBackground = true,
            .constructTitle = true,
        };
        if (auto propEditor = properties::CreatePropertyEditor(params))
        {
            world->AddChild(m_ScrollBoxContent, propEditor->GetWidgetId());
            m_PropertyEditors.push_back(propEditor);
        }
        else
        {
            auto propTextEntity = properties::util::CreateMissingPropertyEditorText(reflectClass, 0.f, 0);
            world->AddChild(m_ScrollBoxContent, propTextEntity);
        }
    }
}
