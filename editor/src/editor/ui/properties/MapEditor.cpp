#include "MapEditor.h"
#include "editor/ui/Style.h"
#include "editor/ui/properties/util/PropertyUtil.h"
#include "editor/ui/util/ButtonUtil.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/io/VFS.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/CollapsingHeaderComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"

namespace se::editor::ui::properties
{
    DEFINE_CONTAINER_PROPERTY_EDITOR("std::map<>", MapEditor)
    DEFINE_CONTAINER_PROPERTY_EDITOR("std::unordered_map<>", MapEditor)

    void MapEditor::SetValue(void* value, const reflect::Type* type)
    {
        if (SPARK_VERIFY(type->IsContainer()))
        {
            m_MapType = static_cast<const reflect::Type_Container*>(type);
            m_Value = value;
        }
    }

    void MapEditor::ConstructUI(const PropertyEditorParams& params)
    {
        PropertyEditor::ConstructUI(params);

        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();
        auto assetManager = asset::AssetManager::Get();

        auto listBG = world->CreateEntity(editor->GetEditorScene(), "Vector Editor BG");
        auto* listRect = world->AddComponent<RectTransformComponent>(listBG);
        world->AddComponent<WidgetComponent>(listBG);
        listRect->anchors = { 0.f, 1.f, 0.f, 0.f };
        listRect->minX = 5;
        listRect->maxX = 5;
        auto listBGImage = world->AddComponent<ImageComponent>(listBG);
        std::shared_ptr<render::Material> bgMaterial = assetManager->GetAsset<render::Material>("/engine_assets/materials/editor_containerbg.sass");
        listBGImage->materialInstance = std::make_shared<render::MaterialInstance>(bgMaterial);
        world->AddChild(m_Content, listBG);

        m_VerticalBox = world->CreateEntity(editor->GetEditorScene(), "Vector Editor Vertical Box");
        auto* verticalBoxRect = world->AddComponent<RectTransformComponent>(m_VerticalBox);
        verticalBoxRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        world->AddComponent<WidgetComponent>(m_VerticalBox);
        auto verticalBox = world->AddComponent<VerticalBoxComponent>(m_VerticalBox);
        verticalBox->spacing = 5;
        world->AddChild(listBG, m_VerticalBox);

        auto buttonContainer = world->CreateEntity(editor->GetEditorScene(), "New Button Container");
        auto* buttonRect = world->AddComponent<RectTransformComponent>(buttonContainer);
        world->AddComponent<WidgetComponent>(buttonContainer);
        buttonRect->anchors = { 0.f, 1.f, 0.f, 0.f };
        world->AddChild(m_VerticalBox, buttonContainer);

        auto newButtonEntity = world->CreateEntity(editor->GetEditorScene(), "New Button");
        world->AddComponent<WidgetComponent>(newButtonEntity);
        ui::util::AddIconButton(newButtonEntity, "/engine_assets/textures/editor_plus.sass", [this, world]
        {
            auto inputComp = world->GetSingletonComponent<input::InputComponent>();
            const auto& derivedTypes = m_MapType->GetContainedValueType(nullptr)->GetDerivedTypes();
            se::ui::util::ContextMenuParams params = {
                .fontSize = style::FontSize,
                .mousePos = { inputComp->mouseX, inputComp->mouseY },
                .scene = Application::Get()->GetEditor()->GetEditorScene()
            };
            for (auto* type : derivedTypes)
            {
                params.AddOption(type->GetTypeName(nullptr), [target = m_Target, mapType = m_MapType, type]()
                {
                    void* map = target.resolve(target.entity);
                    if (!map)
                    {
                        return;
                    }
                    util::PushEdit(target,
                    [mapType, type](void* value) { mapType->AddElement(value, type); },
                    [mapType, key = mapType->GetNextKey(map)](void* value) { mapType->RemoveElementByKey(value, key); });
                });
            }

            se::ui::util::CreateContextMenu(params);
        });
        auto newButtonRect = world->AddComponent<RectTransformComponent>(newButtonEntity);
        newButtonRect->anchors = { .left = 1.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        newButtonRect->minX = 15;
        newButtonRect->maxY = 15;
        world->AddChild(buttonContainer, newButtonEntity);

        CreateElements();
        m_CachedMapSize = m_MapType->GetNumContainedElements(m_Value);
    }

    void MapEditor::Update()
    {
        size_t vectorSize = m_MapType->GetNumContainedElements(m_Value);
        const bool hasNames = m_MapType->GetContainedKeyType() == reflect::TypeResolver<std::string>::Get();
        const bool renamed = hasNames && std::ranges::any_of(m_ElementNames | std::views::values, [this](const std::string& name)
        {
            return !m_MapType->GetContainedValueByKey(m_Value, name);
        });
        if (renamed || m_CachedMapSize != vectorSize)
        {
            RecreateElements();
            m_CachedMapSize = vectorSize;
        }

        for (const auto& editor : m_Editors | std::ranges::views::values)
        {
            editor->Update();
        }
    }

    void MapEditor::RecreateElements()
    {
        DestroyElements();
        CreateElements();

        auto* transform = Application::Get()->GetWorld()->GetComponent<RectTransformComponent>(m_VerticalBox);
        transform->needsLayout = true;
        se::ui::util::InvalidateParent(m_VerticalBox, nullptr);
    }

    void MapEditor::CreateElements()
    {
        auto* app = Application::Get();
        auto* editor = app->GetEditor();
        auto* world = app->GetWorld();
        size_t numElements = m_MapType->GetNumContainedElements(m_Value);
        if (numElements == 0)
        {
            m_EmptyItem = world->CreateEntity(editor->GetEditorScene(), "Title");
            world->AddComponent<WidgetComponent>(m_EmptyItem);
            auto text = world->AddComponent<TextComponent>(m_EmptyItem);
            text->font = style::FontPath;
            text->fontSize = style::FontSize;
            text->text = "empty.";
            auto textRect = world->AddComponent<RectTransformComponent>(m_EmptyItem);
            textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
            textRect->minX = 5;
            world->AddChild(m_VerticalBox, m_EmptyItem);
        }
        else
        {
            for (size_t i = 0; i < numElements; ++i)
            {
                InstantiateElementUI(i);
            }
        }
    }

    void MapEditor::DestroyElements()
    {
        auto* world = Application::Get()->GetWorld();
        if (m_EmptyItem != ecs::InvalidEntity)
        {
            world->DestroyEntity(m_EmptyItem);
            m_EmptyItem = ecs::InvalidEntity;
        }

        for (const auto& editor : m_Editors)
        {
            editor.second->DestroyUI();
        }
        m_Editors.clear();
        m_ElementNames.clear();
    }

    void MapEditor::InstantiateElementUI(size_t i)
    {
        reflect::Type* stringType = reflect::TypeResolver<std::string>::Get();
        std::string propName = std::format("{}", i);
        if (m_MapType->GetContainedKeyType() == stringType)
        {
            const void* value = m_MapType->GetContainedKeyByIndex(m_Value, i);
            propName = *(std::string*)value;
        }

        InstantiateElementUI(propName, m_MapType->GetContainedValueByIndex(m_Value, i));
    }

    void MapEditor::InstantiateElementUI(const std::any& key, void* element)
    {
        auto app = Application::Get();
        auto world = app->GetWorld();
        auto editor = app->GetEditor();

        // only supporting string keys until I have a need for other types.
        const auto& propName = std::any_cast<std::string>(key);

        auto containedType = m_MapType->GetContainedValueType(element);

        auto entity = world->CreateEntity(editor->GetEditorScene(), propName);
        auto rect = world->AddComponent<RectTransformComponent>(entity);
        rect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        rect->minX = 2;
        rect->maxX = 15;
        world->AddComponent<WidgetComponent>(entity);

        PropertyEditorParams propertyParams = {
            .name = propName + ": " + containedType->GetTypeName(element),
            .type = containedType,
            .value = element,
            .anchors = se::ui::Anchors(0.f, 1.f, 0.f, 0.f),
            .collapsed = true,
            .withBackground = false,
            .constructTitle = true,
            .titleModeOverride = PropertyTitleMode::NextLine,
            .editableTitle = m_MapType->GetContainedKeyType() == reflect::TypeResolver<std::string>::Get(),
            .contextOptions = {
                std::make_pair("Rename", [this, world, entity]()
                {
                    auto it = m_Editors.find(entity);
                    if (it != m_Editors.end())
                    {
                        const std::string oldName = m_ElementNames.at(entity);

                        auto onCancelled = [this, world, entity, oldName](EditableTextComponent* textComp)
                        {
                            const void* element = m_MapType->GetContainedValueByKey(m_Value, oldName);
                            textComp->text = oldName + ": " + m_MapType->GetContainedValueType(element)->GetTypeName(element);

                            auto it = m_Editors.find(entity);
                            const CollapsingHeaderComponent* collapsingHeader = world->GetComponent<CollapsingHeaderComponent>(it->second->GetWidgetId());
                            WidgetComponent* buttonWidget = world->GetComponent<WidgetComponent>(collapsingHeader->titleButton);
                            buttonWidget->updateEnabled = true;
                            buttonWidget->visibility = se::ui::Visibility::Hidden;
                        };

                        auto onComitted = [this, oldName, onCancelled](const std::string& newName, EditableTextComponent* textComp)
                        {
                            onCancelled(textComp);
                            if (m_MapType->GetContainedValueByKey(m_Value, newName))
                            {
                                return;
                            }
                            util::PushEdit(m_Target,
                            [mapType = m_MapType, oldName, newName](void* value) { mapType->ChangeKey(value, oldName, newName); },
                            [mapType = m_MapType, oldName, newName](void* value) { mapType->ChangeKey(value, newName, oldName); });
                        };

                        it->second->BeginRename(oldName, onComitted, onCancelled);
                    }
                }),
                std::make_pair("Delete", [target = m_Target, mapType = m_MapType, propName]
                {
                    void* map = target.resolve(target.entity);
                    if (!map || !mapType->GetContainedValueByKey(map, propName))
                    {
                        return;
                    }
                    const std::any oldVal = mapType->GetContainedValueByKeyCopy(map, propName);
                    util::PushEdit(target,
                    [mapType, propName](void* value) { mapType->RemoveElementByKey(value, propName); },
                    [mapType, propName, oldVal](void* value)
                    {
                        const std::any key = mapType->AddElement(value, oldVal);
                        mapType->ChangeKey(value, key, propName);
                    });
                })
            },
            .entity = m_Target.entity,
            .resolve = util::ResolveChild(m_Target.resolve, [mapType = m_MapType, propName](void* map) { return mapType->GetContainedValueByKey(map, propName); })
        };
        auto propertyEditor = CreatePropertyEditor(propertyParams);
        if (!propertyEditor)
        {
            auto text = util::CreateMissingPropertyEditorText(containedType, 0.f, 0);
            world->AddChild(entity, text);
        }
        else if (propertyEditor->GetWidgetId() != ecs::InvalidEntity)
        {
            world->AddChild(entity, propertyEditor->GetWidgetId());
            m_Editors.insert(std::make_pair(entity, propertyEditor));
            m_ElementNames.insert(std::make_pair(entity, propName));
        }

        world->AddChild(m_VerticalBox, entity);
    }
}
