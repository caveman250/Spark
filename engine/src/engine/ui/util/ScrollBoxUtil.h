#pragma once

namespace se::ui::components
{
    struct RectTransformComponent;
    struct ScrollBoxComponent;
    struct ScrollViewComponent;
}

namespace se::ui::util
{
    struct NewScrollBox
    {
        components::ScrollBoxComponent* scrollBox = nullptr;
        components::ScrollViewComponent* scrollView = nullptr;
        components::RectTransformComponent* transform = nullptr;
        ecs::Id scrollBoxEntity = ecs::InvalidEntity;
        ecs::Id scrollViewEntity = ecs::InvalidEntity;
        ecs::Id scrollBarEntity = ecs::InvalidEntity;
        ecs::Id horizontalScrollBarEntity = ecs::InvalidEntity;
    };

    // Space kept beside or below the scroll view for each scroll bar.
    constexpr float ScrollBarGutterSize = 10.f;

    NewScrollBox CreateScrollBox(const ecs::Id& scene,
                                 bool verticalScrolling = true,
                                 bool horizontalScrolling = false);
}
