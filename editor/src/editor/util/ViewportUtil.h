#pragma once

#include "engine/geo/Ray.h"
#include "engine/math/math.h"

namespace se::camera
{
    struct ActiveCameraComponent;
}

namespace se::input
{
    struct InputComponent;
}

namespace se::editor::util
{
    inline math::Vec2 GetViewportRelativeMousePosition(int mouseX,
                                                       int mouseY,
                                                       const math::IntVec2& viewportTopLeft)
    {
        return {
            static_cast<float>(mouseX - viewportTopLeft.x),
            static_cast<float>(mouseY - viewportTopLeft.y)
        };
    }

    math::IntVec2 ScreenSpaceToGameViewportSpace(int mouseX,
                                                 int mouseY);
    bool PosWithinViewport(int mouseX,
                           int mouseY);

    geo::Ray GetEditorMouseRay(const input::InputComponent* inputComp,
                               const camera::ActiveCameraComponent* cameraComp);
}
