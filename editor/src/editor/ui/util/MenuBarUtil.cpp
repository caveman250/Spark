#include "MenuBarUtil.h"

#include "editor/components/MenuBarMenuComponent.h"
#include "editor/ui/profiler/util/ColorUtil.h"
#include "editor/ui/profiler/util/ProfilerWidgetUtil.h"
#include "engine/Application.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "platform/NativeMenuBar.h"

namespace se::editor::ui::util
{
    namespace
    {
        constexpr float MenuBarHeight = 24.f;
        constexpr float CharacterWidth = 8.f;
        constexpr float TitlePadding = 10.f;
        constexpr int FontSize = 14;
        constexpr float DropDownPadding = 2.f;
        constexpr auto BackgroundMaterial = "/engine_assets/materials/editor_menu_bg.sass";

        std::shared_ptr<render::MaterialInstance> CreateHighlightMaterial()
        {
            return profiler::util::CreateBarMaterial(profiler::util::EventColor(0));
        }

        void CloseMenu(components::MenuBarMenuComponent& menu)
        {
            if (*menu.isOpen)
            {
                Application::Get()->GetWorld()->DestroyEntity(menu.dropDown);
                *menu.isOpen = false;
            }
        }

        void OpenMenu(const ecs::Id& entity)
        {
            auto* world = Application::Get()->GetWorld();

            for (const auto& sibling : world->GetChildren(world->GetComponent<components::MenuBarMenuComponent>(entity)->menuBar))
            {
                CloseMenu(*world->GetComponent<components::MenuBarMenuComponent>(sibling));
            }

            auto* menu = world->GetComponent<components::MenuBarMenuComponent>(entity);
            menu->openedByHover = false;
            const auto& rect = world->GetComponent<se::ui::components::RectTransformComponent>(entity)->rect;

            se::ui::util::ContextMenuParams params = {
                .fontSize = FontSize,
                .verticalPadding = DropDownPadding,
                .background = BackgroundMaterial,
                .mousePos = { rect.topLeft.x, rect.topLeft.y + rect.size.y },
                .scene = *entity.scene,
                .options = menu->options,
                .ownerRect = rect,
                .isOpen = menu->isOpen
            };
            menu->dropDown = se::ui::util::CreateContextMenu(params);
        }
    }

    MenuBar CreateMenuBar(const ecs::Id& scene, const float top)
    {
        auto* world = Application::Get()->GetWorld();
        MenuBar menuBar = { .scene = scene };
        if (NativeMenuBar::IsSupported())
        {
            return menuBar;
        }
        menuBar.height = MenuBarHeight;

        menuBar.entity = world->CreateEntity(scene, "Menu Bar");
        auto* transform = world->AddComponent<se::ui::components::RectTransformComponent>(menuBar.entity);
        transform->anchors = { 0.f, 1.f, 0.f, 0.f };
        transform->minY = top;
        transform->maxY = top + MenuBarHeight;
        transform->needsLayout = true;
        world->AddComponent<se::ui::components::WidgetComponent>(menuBar.entity);
        world->AddComponent<se::ui::components::MouseInputComponent>(menuBar.entity);
        auto* image = world->AddComponent<se::ui::components::ImageComponent>(menuBar.entity);
        image->materialInstance = std::make_shared<render::MaterialInstance>(BackgroundMaterial);

        return menuBar;
    }

    void AddMenu(MenuBar& menuBar, const std::string& title, const MenuOptions& options)
    {
        if (NativeMenuBar::IsSupported())
        {
            NativeMenuBar::AddMenu(title, options);
            return;
        }

        auto* world = Application::Get()->GetWorld();
        const float width = static_cast<float>(title.size()) * CharacterWidth + TitlePadding * 2.f;

        const ecs::Id entity = world->CreateEntity(menuBar.scene, title + " Menu");
        auto* transform = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
        transform->anchors = { 0.f, 0.f, 0.f, 1.f };
        transform->minX = menuBar.nextMenuX;
        transform->maxX = menuBar.nextMenuX + width;
        world->AddComponent<se::ui::components::WidgetComponent>(entity);
        world->AddComponent<se::ui::components::MouseInputComponent>(entity);
        auto* image = world->AddComponent<se::ui::components::ImageComponent>(entity);
        auto* hover = world->AddComponent<se::ui::components::HoverHighlightComponent>(entity);
        hover->normal = std::make_shared<render::MaterialInstance>(BackgroundMaterial);
        hover->highlighted = CreateHighlightMaterial();
        image->materialInstance = hover->normal;

        const ecs::Id buttonEntity = world->CreateEntity(menuBar.scene, title + " Button");
        auto* buttonTransform = world->AddComponent<se::ui::components::RectTransformComponent>(buttonEntity);
        buttonTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
        auto* button = world->AddComponent<se::ui::components::ButtonComponent>(buttonEntity);
        auto* buttonWidget = world->AddComponent<se::ui::components::WidgetComponent>(buttonEntity);
        buttonWidget->visibility = se::ui::Visibility::Hidden;

        auto* menu = world->AddComponent<components::MenuBarMenuComponent>(entity);
        menu->menuBar = menuBar.entity;
        menu->options = options;
        menu->onSwitchRequested.Subscribe([entity]
        {
            OpenMenu(entity);
            Application::Get()->GetWorld()->GetComponent<components::MenuBarMenuComponent>(entity)->openedByHover = true;
        });
        button->onPressed.Subscribe([entity](const input::MouseButton mouseButton)
        {
            if (mouseButton != input::MouseButton::Left)
            {
                return;
            }

            auto* pressedMenu = Application::Get()->GetWorld()->GetComponent<components::MenuBarMenuComponent>(entity);
            const bool openedByHover = std::exchange(pressedMenu->openedByHover, false);
            if (*pressedMenu->isOpen)
            {
                if (openedByHover)
                {
                    return;
                }

                CloseMenu(*pressedMenu);
            }
            else
            {
                OpenMenu(entity);
            }
        });

        const ecs::Id labelEntity = world->CreateEntity(menuBar.scene, title + " Label");
        auto* labelTransform = world->AddComponent<se::ui::components::RectTransformComponent>(labelEntity);
        labelTransform->anchors = { 0.f, 1.f, 0.f, 1.f };
        labelTransform->minY = 4;
        world->AddComponent<se::ui::components::WidgetComponent>(labelEntity);
        auto* label = world->AddComponent<se::ui::components::TextComponent>(labelEntity);
        label->font = "/engine_assets/fonts/CascadiaCode.sass";
        label->fontSize = FontSize;
        label->text = title;
        label->alignment = se::ui::text::Alignment::Center;
        label->wrap = se::ui::text::WrapMode::Crop;
        world->AddChild(entity, labelEntity);
        world->AddChild(entity, buttonEntity);
        world->AddChild(menuBar.entity, entity);

        menuBar.nextMenuX += width;
    }

    void AddFileMenu(MenuBar& menuBar, const MenuOptions& options, const MenuOptions& appOptions)
    {
        if (NativeMenuBar::IsSupported())
        {
            NativeMenuBar::AddAppMenuItems(appOptions);
            NativeMenuBar::AddMenu("File", options);
            return;
        }

        MenuOptions allOptions = options;
        allOptions.insert(allOptions.end(), appOptions.begin(), appOptions.end());
        AddMenu(menuBar, "File", allOptions);
    }
}
