#include "ScrollBoxUtil.h"

#include "engine/asset/AssetManager.h"
#include "engine/asset/shader/Shader.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/ScrollBoxComponent.h"
#include "engine/ui/components/ScrollViewComponent.h"
#include "engine/ui/components/WidgetComponent.h"

namespace se::ui::util
{
    namespace
    {
        constexpr float ScrollBarThickness = 5.f;
        constexpr float ScrollBarLength = 25.f;
        constexpr float ScrollBarPadding = 5.f;

        ecs::Id CreateScrollBar(ecs::World* world, const ecs::Id& scene, const std::string& name)
        {
            const auto entity = world->CreateEntity(scene, name);
            // Before the image, so the visibility can be set straight away.
            world->AddComponent<components::WidgetComponent>(entity);
            const auto image = world->AddComponent<components::ImageComponent>(entity);
            image->materialInstance = std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_scroll_bar.sass");
            world->AddComponent<components::RectTransformComponent>(entity);
            return entity;
        }
    }

    NewScrollBox CreateScrollBox(const ecs::Id& scene,
                                 const bool verticalScrolling,
                                 const bool horizontalScrolling)
    {
        NewScrollBox ret = {};

        const auto world = Application::Get()->GetWorld();

        ret.scrollBoxEntity = world->CreateEntity(scene, "ScrollBox");
        ret.scrollBox = world->AddComponent<components::ScrollBoxComponent>(ret.scrollBoxEntity);
        ret.scrollBox->verticalScrolling = verticalScrolling;
        ret.scrollBox->horizontalScrolling = horizontalScrolling;
        ret.transform = world->AddComponent<components::RectTransformComponent>(ret.scrollBoxEntity);
        ret.transform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };

        ret.scrollViewEntity = world->CreateEntity(scene, "ScrollView");
        world->AddComponent<components::WidgetComponent>(ret.scrollViewEntity);
        ret.scrollView = world->AddComponent<components::ScrollViewComponent>(ret.scrollViewEntity);
        const auto scrollViewTransform = world->AddComponent<components::RectTransformComponent>(ret.scrollViewEntity);
        scrollViewTransform->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        scrollViewTransform->maxX = verticalScrolling ? ScrollBarGutterSize : 0.f;
        scrollViewTransform->maxY = horizontalScrolling ? ScrollBarGutterSize : 0.f;
        const auto scrollViewMouseEventComp = world->AddComponent<components::MouseInputComponent>(ret.scrollViewEntity);
        scrollViewMouseEventComp->receivesScrollEvents = true;
        scrollViewMouseEventComp->buttonMask = 0;
        world->AddChild(ret.scrollBoxEntity, ret.scrollViewEntity);

        // The scroll bars are added after the view so that they draw on top of its content.
        if (verticalScrolling)
        {
            ret.scrollBarEntity = CreateScrollBar(world, scene, "Scroll Bar");
            const auto scrollBarRect = world->GetComponent<components::RectTransformComponent>(ret.scrollBarEntity);
            scrollBarRect->anchors = { 1.f, 1.f, 0.f, 0.f };
            scrollBarRect->minX = ScrollBarGutterSize;
            scrollBarRect->maxX = ScrollBarThickness;
            scrollBarRect->minY = ScrollBarPadding;
            scrollBarRect->maxY = ScrollBarPadding + ScrollBarLength;
            std::function scrollCb =
                [scrollBarEntity = ret.scrollBarEntity](const components::RectTransformComponent* scrollRect,
                                                        const float scrollAmount)
            {
                const auto rect = Application::Get()->GetWorld()->GetComponent<components::RectTransformComponent>(scrollBarEntity);
                const auto contentScale = Application::Get()->GetWindow()->GetContentScale();
                const float availableSize = scrollRect->rect.size.y / contentScale - ScrollBarLength - ScrollBarPadding * 2.f;

                rect->minY = ScrollBarPadding + availableSize * scrollAmount;
                rect->maxY = rect->minY + ScrollBarLength;
                rect->needsLayout = true;

                rect->rect.topLeft.y = scrollRect->rect.topLeft.y + static_cast<int>(rect->minY * contentScale);
            };
            ret.scrollView->onScrolled.Subscribe(std::move(scrollCb));
            world->AddChild(ret.scrollBoxEntity, ret.scrollBarEntity);
        }

        if (horizontalScrolling)
        {
            ret.horizontalScrollBarEntity = CreateScrollBar(world, scene, "Horizontal Scroll Bar");
            // Hidden until there is something to scroll.
            world->GetComponent<components::WidgetComponent>(ret.horizontalScrollBarEntity)->visibility = Visibility::Collapsed;
            const auto scrollBarRect = world->GetComponent<components::RectTransformComponent>(ret.horizontalScrollBarEntity);
            scrollBarRect->anchors = { 0.f, 0.f, 1.f, 1.f };
            scrollBarRect->minX = ScrollBarPadding;
            scrollBarRect->maxX = ScrollBarPadding + ScrollBarLength;
            scrollBarRect->minY = ScrollBarGutterSize;
            scrollBarRect->maxY = ScrollBarThickness;
            std::function scrollCb =
                [scrollBarEntity = ret.horizontalScrollBarEntity](const components::RectTransformComponent* viewRect,
                                                                  const double scrollAmount,
                                                                  const bool canScroll)
            {
                const auto world = Application::Get()->GetWorld();
                const auto widget = world->GetComponent<components::WidgetComponent>(scrollBarEntity);
                const auto visibility = canScroll ? Visibility::Visible : Visibility::Collapsed;
                if (widget->visibility != visibility)
                {
                    widget->visibility = visibility;
                    widget->dirty = true;
                }
                if (!canScroll)
                {
                    return;
                }

                const auto rect = world->GetComponent<components::RectTransformComponent>(scrollBarEntity);
                const auto contentScale = Application::Get()->GetWindow()->GetContentScale();
                const float availableSize = viewRect->rect.size.x / contentScale - ScrollBarLength - ScrollBarPadding * 2.f;

                rect->minX = ScrollBarPadding + availableSize * static_cast<float>(scrollAmount);
                rect->maxX = rect->minX + ScrollBarLength;

                // The view stops short of the box's bottom edge by the gutter the bar sits in.
                const int boxBottom = viewRect->rect.topLeft.y + viewRect->rect.size.y +
                    static_cast<int>(ScrollBarGutterSize * contentScale);
                rect->rect.topLeft = { viewRect->rect.topLeft.x + static_cast<int>(rect->minX * contentScale),
                                       boxBottom - static_cast<int>(rect->minY * contentScale) };
                rect->rect.size = { static_cast<int>(ScrollBarLength * contentScale),
                                    static_cast<int>((rect->minY - rect->maxY) * contentScale) };
            };
            ret.scrollView->onHorizontalScrollUpdated.Subscribe(std::move(scrollCb));
            world->AddChild(ret.scrollBoxEntity, ret.horizontalScrollBarEntity);
        }

        return ret;
    }
}
