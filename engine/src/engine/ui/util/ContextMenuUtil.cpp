#include "ContextMenuUtil.h"

#include "engine/Application.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/VerticalBoxComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/TextComponent.h"
#include "engine/asset/font/Font.h"
#include "engine/render/Material.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/ContextMenuComponent.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/util/ScrollBoxUtil.h"

namespace se::ui::util
{
    void ContextMenuParams::AddOption(const std::string& name,
        const std::function<void()>& cb)
    {
        options.push_back(std::make_pair(name, cb));
    }

    ecs::Id CreateContextMenu(ContextMenuParams& params)
    {
        ecs::Id contextMenu = {};

        auto app = Application::Get();
        auto world = app->GetWorld();
        auto window = app->GetWindow();
        auto assetManager = asset::AssetManager::Get();
        auto font = assetManager->GetAsset<asset::Font>("/engine_assets/fonts/CascadiaCode.sass");

        contextMenu = world->CreateEntity(params.scene, "Context Menu");
        auto contextMenuTransform = world->AddComponent<RectTransformComponent>(contextMenu);
        contextMenuTransform->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 0.f };
        contextMenuTransform->layer = -1;
        contextMenuTransform->minY = params.mousePos.y / window->GetContentScale();
        contextMenuTransform->maxY = contextMenuTransform->minY + 1;
        contextMenuTransform->minX = params.mousePos.x / window->GetContentScale();
        contextMenuTransform->maxX = contextMenuTransform->minX + params.minWidth;
        world->AddComponent<WidgetComponent>(contextMenu);
        world->AddComponent<MouseInputComponent>(contextMenu);
        auto contextMenuComp = world->AddComponent<ContextMenuComponent>(contextMenu);
        contextMenuComp->ownerRect = params.ownerRect;
        contextMenuComp->isOpen = params.isOpen;
        if (params.isOpen)
        {
            *params.isOpen = true;
        }
        auto image = world->AddComponent<ImageComponent>(contextMenu);
        image->materialInstance = std::make_shared<render::MaterialInstance>(params.background);

        auto verticalBox = world->CreateEntity(params.scene, "Vertical Box");
        auto verticalBoxComp = world->AddComponent<VerticalBoxComponent>(verticalBox);
        verticalBoxComp->paddingTop = 2 + params.verticalPadding;
        verticalBoxComp->paddingBottom = params.verticalPadding;
        verticalBoxComp->paddingLeft = 2;
        verticalBoxComp->paddingRight = 2;
        auto verticalBoxTransform = world->AddComponent<RectTransformComponent>(verticalBox);
        verticalBoxTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        verticalBoxTransform->layer = -1;
        auto verticalBoxWidget = world->AddComponent<WidgetComponent>(verticalBox);
        world->AddComponent<MouseInputComponent>(verticalBox);

        for (size_t i = 0; i < params.options.size(); ++i)
        {
            const auto& option = params.options[i];

            auto textEntity = world->CreateEntity(params.scene, "Label");
            auto text = world->AddComponent<TextComponent>(textEntity);
            text->font = "/engine_assets/fonts/CascadiaCode.sass";
            text->fontSize = params.fontSize;
            text->text = option.first;
            auto textRect = world->AddComponent<RectTransformComponent>(textEntity);
            world->AddComponent<WidgetComponent>(textEntity);

            ecs::Id rowEntity = textEntity;
            if (params.highlight)
            {
                rowEntity = world->CreateEntity(params.scene, "Option");
                auto rowRect = world->AddComponent<RectTransformComponent>(rowEntity);
                rowRect->minHeight = static_cast<float>(params.fontSize) + 8.f;
                world->AddComponent<WidgetComponent>(rowEntity);
                world->AddComponent<MouseInputComponent>(rowEntity);
                auto rowImage = world->AddComponent<ImageComponent>(rowEntity);
                auto hover = world->AddComponent<HoverHighlightComponent>(rowEntity);
                hover->normal = std::make_shared<render::MaterialInstance>(params.background);
                hover->highlighted = std::make_shared<render::MaterialInstance>(*params.highlight);
                rowImage->materialInstance = hover->normal;

                textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
                textRect->minX = 6;
                textRect->minY = 4;
                text->wrap = text::WrapMode::Crop;
                world->AddChild(rowEntity, textEntity);
            }
            world->AddChild(verticalBox, rowEntity);

            auto textButtonEntity = world->CreateEntity(params.scene, "Button");
            auto buttonRect = world->AddComponent<RectTransformComponent>(textButtonEntity);
            buttonRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
            auto textButton = world->AddComponent<ButtonComponent>(textButtonEntity);
            textButton->onReleased.Subscribe([world, option, contextMenu, isOpen = params.isOpen](input::MouseButton, bool)
            {
                if (isOpen)
                {
                    *isOpen = false;
                }
                option.second();
                world->DestroyEntity(contextMenu);
            });
            auto optionWidget = world->AddComponent<WidgetComponent>(textButtonEntity);
            optionWidget->visibility = Visibility::Hidden;
            world->AddChild(rowEntity, textButtonEntity);
        }

        Rect windowRect = Rect {
            .topLeft = math::IntVec2(0, 0),
            .size = math::IntVec2(window->GetWidth(), window->GetHeight())
        };
        contextMenuTransform->rect = CalculateScreenSpaceRect(*contextMenuTransform, windowRect);
        auto desiredHeight = DesiredSizeCalculator::GetDesiredSize(params.system,
            verticalBox,
            verticalBoxWidget,
            *contextMenuTransform,
            *verticalBoxTransform,
            verticalBoxComp).y;
        // The desired size counts padding unscaled, while the layout scales it.
        desiredHeight += static_cast<int>(params.verticalPadding * 2.f * (window->GetContentScale() - 1.f));

        if (desiredHeight < 400 * window->GetContentScale())
        {
            world->AddChild(contextMenu, verticalBox);
            contextMenuTransform->maxY = contextMenuTransform->minY + desiredHeight / window->GetContentScale();
        }
        else
        {
            contextMenuTransform->maxY = contextMenuTransform->minY + 400;
            auto scrollBox = CreateScrollBox(params.scene);
            world->AddChild(contextMenu, scrollBox.scrollBoxEntity);
            world->AddChild(scrollBox.scrollViewEntity, verticalBox);
        }

        auto windowSize = windowRect.size / window->GetContentScale();

        if (contextMenuTransform->maxX > windowSize.x)
        {
            int delta = static_cast<int>(contextMenuTransform->maxX) - windowSize.x;
            contextMenuTransform->maxX -= delta;
            contextMenuTransform->minX -= delta;
        }
        if (contextMenuTransform->maxY > windowSize.y)
        {
            int delta = static_cast<int>(contextMenuTransform->maxY) - windowSize.y;
            contextMenuTransform->maxY -= delta;
            contextMenuTransform->minY -= delta;
        }

        return contextMenu;
    }
}
