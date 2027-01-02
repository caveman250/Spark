#pragma once

#include "spark.h"
#include "engine/asset/texture/Texture.h"
#include "engine/ecs/Signal.h"
#include "engine/ecs/Component.h"
#include "engine/asset/AssetReference.h"
#include "engine/input/InputComponent.h"
#include "engine/render/MaterialInstance.h"

namespace se::ui::systems
{
    class ButtonSystem;
}

namespace se::ui::components
{
    struct ButtonComponent : ecs::Component
    {
        SPARK_WIDGET_COMPONENT()

        bool pressed = false;
        bool hovered = false;
        input::MouseButton pressedButton = {};
        std::time_t timePressed = 0;

        SPARK_MEMBER(Serialized)
        asset::AssetReference<asset::Texture> image = {};

        SPARK_MEMBER(Serialized)
        asset::AssetReference<asset::Texture> pressedImage = {};

        SPARK_MEMBER(Serialized)
        asset::AssetReference<asset::Texture> hoveredImage = {};

        std::shared_ptr<render::MaterialInstance> material = {};
        std::shared_ptr<render::MaterialInstance> pressedMaterial = {};
        std::shared_ptr<render::MaterialInstance> hoveredMaterial = {};

        SPARK_MEMBER(Serialized)
        ecs::Signal<input::MouseButton> onPressed = {};

        SPARK_MEMBER(Serialized)
        ecs::Signal<input::MouseButton> onDoubleClick = {};

        math::IntVec2 pressedPosition = {};
        bool isDragging = false;

        ecs::Signal<input::MouseButton> onDragged = {};

        // button, wasDoubleClick
        ecs::Signal<input::MouseButton, bool> onReleased = {};

    private:
        bool lastPressed = false;
        bool lastPressWasDoubleClick = false;
        bool lastHovered = false;

        friend class systems::ButtonSystem;
    };
}
