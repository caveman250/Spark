#include "SearchPopupUtil.h"

#include "editor/Editor.h"
#include "engine/Application.h"
#include "engine/asset/util/AssetUtil.h"
#include "engine/string/util/StringUtil.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ContextMenuComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "engine/ui/util/ScrollBoxUtil.h"

using namespace se::ui::components;

namespace se::editor::ui
{
    static constexpr float PickerWidth = 360.f;
    static constexpr float PickerHeight = 320.f;
    static constexpr float PickerSearchHeight = 22.f;
    static constexpr float PickerBorder = 2.f;
    static constexpr int PickerFontSize = 14;
    static constexpr const char* PickerFont = "/engine_assets/fonts/CascadiaCode.sass";

    static void AddRow(const SearchPopupUtil& picker, const std::string& label, const std::string& value)
    {
        auto* world = Application::Get()->GetWorld();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();

        const auto row = world->CreateEntity(scene, "Search Picker Row");
        world->AddComponent<RectTransformComponent>(row)->minHeight = PickerFontSize + 8.f;
        world->AddComponent<WidgetComponent>(row);
        world->AddComponent<MouseInputComponent>(row);
        const auto image = world->AddComponent<ImageComponent>(row);
        const auto hover = world->AddComponent<HoverHighlightComponent>(row);
        hover->normal = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_context_menu.sass");
        hover->highlighted = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_tree_hovered.sass");
        image->materialInstance = hover->normal;

        const auto textEntity = world->CreateEntity(scene, "Label");
        const auto text = world->AddComponent<TextComponent>(textEntity);
        text->font = PickerFont;
        text->fontSize = PickerFontSize;
        text->text = label;
        text->wrap = se::ui::text::WrapMode::Crop;
        const auto textRect = world->AddComponent<RectTransformComponent>(textEntity);
        textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        textRect->minX = 6;
        textRect->minY = 4;
        world->AddComponent<WidgetComponent>(textEntity);
        world->AddChild(row, textEntity);
        world->AddChild(picker.list, row);

        const auto buttonEntity = world->CreateEntity(scene, "Button");
        world->AddComponent<RectTransformComponent>(buttonEntity)->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        const auto button = world->AddComponent<ButtonComponent>(buttonEntity);
        button->onReleased.Subscribe([selection = picker.selection, value](const input::MouseButton mouseButton, bool)
        {
            if (mouseButton == input::MouseButton::Left)
            {
                *selection = value;
            }
        });
        world->AddComponent<WidgetComponent>(buttonEntity)->visibility = se::ui::Visibility::Hidden;
        world->AddChild(row, buttonEntity);
    }

    static void RebuildList(SearchPopupUtil& picker)
    {
        auto* world = Application::Get()->GetWorld();
        if (picker.list != ecs::InvalidEntity)
        {
            world->DestroyEntity(picker.list);
        }

        picker.list = world->CreateEntity(Application::Get()->GetEditor()->GetEditorScene(), "Search Picker List");
        world->AddComponent<VerticalBoxComponent>(picker.list);
        const auto listRect = world->AddComponent<RectTransformComponent>(picker.list);
        listRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        listRect->layer = se::ui::util::ContextMenuLayer;
        world->AddComponent<WidgetComponent>(picker.list);
        world->AddComponent<MouseInputComponent>(picker.list);
        world->AddChild(picker.scrollView, picker.list);

        const std::string filter = string::util::ToLower(picker.filter);
        for (const auto& entry : picker.entries)
        {
            const bool matches = string::util::ToLower(entry.label).contains(filter);
            if (matches)
            {
                AddRow(picker, entry.label, entry.value);
            }
        }

        world->GetComponent<RectTransformComponent>(picker.root)->needsLayout = true;
    }

    SearchPopupUtil OpenAssetSearchPopup(const reflect::Type* assetType, const math::IntVec2& mousePos)
    {
        std::vector<SearchPopupEntry> entries = { { .label = "None" } };
        auto paths = asset::util::GetAssetPathsOfType(assetType);
        std::ranges::sort(paths, {}, [](const std::string& path) { return string::util::ToLower(asset::util::AssetNameFromPath(path)); });
        for (const auto& path : paths)
        {
            entries.push_back({ .label = asset::util::AssetNameFromPath(path), .value = path });
        }

        return OpenSearchPopup(std::move(entries), mousePos);
    }

    SearchPopupUtil OpenSearchPopup(std::vector<SearchPopupEntry> entries, const math::IntVec2& mousePos)
    {
        auto* world = Application::Get()->GetWorld();
        const auto* window = Application::Get()->GetWindow();
        const auto scene = Application::Get()->GetEditor()->GetEditorScene();

        SearchPopupUtil picker = {};
        picker.entries = std::move(entries);
        picker.isOpen = std::make_shared<bool>(true);
        picker.selection = std::make_shared<std::optional<std::string>>();

        const float scale = window->GetContentScale();
        picker.root = world->CreateEntity(scene, "Search Picker");
        const auto rootRect = world->AddComponent<RectTransformComponent>(picker.root);
        rootRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 0.f };
        rootRect->layer = se::ui::util::ContextMenuLayer;
        rootRect->minX = std::max(0.f, std::min(mousePos.x / scale, window->GetWidth() / scale - PickerWidth));
        rootRect->maxX = rootRect->minX + PickerWidth;
        rootRect->minY = std::max(0.f, std::min(mousePos.y / scale, window->GetHeight() / scale - PickerHeight));
        rootRect->maxY = rootRect->minY + PickerHeight;
        world->AddComponent<WidgetComponent>(picker.root);
        world->AddComponent<MouseInputComponent>(picker.root);
        world->AddComponent<KeyInputComponent>(picker.root)->keyMask = input::Key::Unknown;
        world->AddComponent<ContextMenuComponent>(picker.root)->isOpen = picker.isOpen;
        world->AddComponent<ImageComponent>(picker.root)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_context_menu.sass");

        const auto searchBackground = world->CreateEntity(scene, "Search Background");
        const auto backgroundRect = world->AddComponent<RectTransformComponent>(searchBackground);
        backgroundRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 0.f };
        backgroundRect->minX = backgroundRect->maxX = backgroundRect->minY = PickerBorder;
        backgroundRect->maxY = PickerBorder + PickerSearchHeight;
        world->AddComponent<WidgetComponent>(searchBackground);
        world->AddComponent<ImageComponent>(searchBackground)->materialInstance =
            std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_darkbg.sass");
        world->AddChild(picker.root, searchBackground);

        const auto search = se::ui::util::CreateEditableText(world, PickerFont, PickerFontSize, scene);
        picker.search = search.entity;
        search.text->wrap = se::ui::text::WrapMode::Crop;
        search.text->onCancelled.Subscribe([isOpen = picker.isOpen, root = picker.root]()
        {
            *isOpen = false;
            Application::Get()->GetWorld()->DestroyEntity(root);
        });
        const auto searchRect = world->AddComponent<RectTransformComponent>(search.entity);
        searchRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        searchRect->minX = searchRect->maxX = 4;
        searchRect->minY = 4;
        world->AddChild(searchBackground, search.entity);

        const auto scrollBox = se::ui::util::CreateScrollBox(scene);
        scrollBox.transform->minX = scrollBox.transform->maxX = scrollBox.transform->maxY = PickerBorder;
        scrollBox.transform->minY = PickerSearchHeight + PickerBorder * 2.f;
        picker.scrollView = scrollBox.scrollViewEntity;
        world->AddChild(picker.root, scrollBox.scrollBoxEntity);

        RebuildList(picker);

        return picker;
    }

    std::optional<std::string> UpdateSearchPopup(SearchPopupUtil& picker)
    {
        if (!picker.isOpen)
        {
            return std::nullopt;
        }

        auto* world = Application::Get()->GetWorld();
        if (!*picker.isOpen)
        {
            picker = {};
            return std::nullopt;
        }

        if (const auto selection = *picker.selection)
        {
            world->DestroyEntity(picker.root);
            picker = {};
            return selection;
        }

        auto* text = world->GetComponent<EditableTextComponent>(picker.search);
        if (!text)
        {
            return std::nullopt;
        }

        if (!picker.focused && text->vertBuffer)
        {
            picker.focused = true;
            se::ui::util::BeginEditingText(nullptr, picker.search, *text, *world->GetComponent<KeyInputComponent>(picker.search));
        }

        const std::string& filter = text->inEditMode ? text->editText : text->text;
        if (filter != picker.filter)
        {
            picker.filter = filter;
            RebuildList(picker);
        }

        return std::nullopt;
    }
}
