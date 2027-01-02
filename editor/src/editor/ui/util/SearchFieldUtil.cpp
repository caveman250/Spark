#include "SearchFieldUtil.h"

#include "editor/Editor.h"
#include "editor/ui/Style.h"
#include "editor/ui/properties/util/PropertyUtil.h"
#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/EditableTextUtil.h"

using namespace se::ui::components;

namespace se::editor::ui::util
{
    static constexpr float SearchIconSize = 14.f;
    static constexpr float SearchIconMargin = 6.f;
    static constexpr float SearchTextLeft = SearchIconMargin * 2.f + SearchIconSize;

    SearchField CreateSearchField(const ecs::Id& parent, const std::string& hint)
    {
        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();

        SearchField field = { .hint = hint };
        field.background = world->CreateEntity(scene, "Search Background");
        world->AddComponent<RectTransformComponent>(field.background);
        world->AddComponent<WidgetComponent>(field.background);
        world->AddComponent<ImageComponent>(field.background)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_field.sass");
        world->AddChild(parent, field.background);

        const auto icon = world->CreateEntity(scene, "Search Icon");
        auto* iconRect = world->AddComponent<RectTransformComponent>(icon);
        iconRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.5f, .bottom = 0.5f };
        iconRect->minX = SearchIconMargin;
        iconRect->maxX = SearchIconMargin + SearchIconSize;
        iconRect->minY = -SearchIconSize / 2.f;
        iconRect->maxY = SearchIconSize / 2.f;
        world->AddComponent<WidgetComponent>(icon);
        world->AddComponent<ImageComponent>(icon)->texture = "/engine_assets/textures/editor_search.sass";
        world->AddChild(field.background, icon);

        field.placeholder = world->CreateEntity(scene, "Search Placeholder");
        auto* placeholderText = world->AddComponent<TextComponent>(field.placeholder);
        placeholderText->font = style::FontPath;
        placeholderText->fontSize = style::FontSize;
        placeholderText->textColour = style::PlaceholderColour;
        placeholderText->text = hint;
        placeholderText->wrap = se::ui::text::WrapMode::Crop;
        auto* placeholderRect = world->AddComponent<RectTransformComponent>(field.placeholder);
        placeholderRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        placeholderRect->minX = SearchTextLeft;
        placeholderRect->minY = 4;
        world->AddComponent<WidgetComponent>(field.placeholder);
        world->AddChild(field.background, field.placeholder);

        const auto search = se::ui::util::CreateEditableText(world, style::FontPath, style::FontSize, scene);
        field.text = search.entity;
        search.text->wrap = se::ui::text::WrapMode::Crop;
        search.text->onCancelled.Subscribe([entity = search.entity]()
        {
            auto* text = Application::Get()->GetWorld()->GetComponent<EditableTextComponent>(entity);
            text->text = {};
            text->editText = {};
        });
        auto* searchRect = world->AddComponent<RectTransformComponent>(search.entity);
        searchRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        searchRect->minX = SearchTextLeft;
        searchRect->maxX = SearchIconMargin;
        searchRect->minY = 4;
        world->AddChild(field.background, search.entity);

        return field;
    }

    std::string UpdateSearchField(SearchField& field)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* text = world->GetComponent<EditableTextComponent>(field.text);
        const std::string& filter = text->inEditMode ? text->editText : text->text;

        world->GetComponent<TextComponent>(field.placeholder)->text =
            filter.empty() && !text->inEditMode ? field.hint : "";

        if (text->inEditMode != field.active)
        {
            field.active = text->inEditMode;
            properties::util::SetFieldActive(field.background, field.active);
        }
        return filter;
    }

    void ClearSearchField(const SearchField& field)
    {
        auto* text = Application::Get()->GetWorld()->GetComponent<EditableTextComponent>(field.text);
        text->text = {};
        text->editText = {};
        text->caretPosition = 0;
        text->selectionStart = text->selectionEnd = -1;
    }
}
