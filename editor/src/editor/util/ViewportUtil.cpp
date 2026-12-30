#include "ViewportUtil.h"
#include "engine/math/util/ViewportUtil.h"

#include "editor/Editor.h"
#include "editor/components/EditorCameraComponent.h"
#include "engine/Application.h"
#include "engine/camera/ActiveCameraComponent.h"
#include "engine/input/InputComponent.h"
#include "engine/math/math.h"
#include "engine/render/Renderer.h"
#include "platform/IWindow.h"

namespace se::editor::util
{
    math::IntVec2 ScreenSpaceToGameViewportSpace(int mouseX,
                                                 int mouseY)
    {
        auto app = Application::Get();
        if (!app->HasEditorUI())
        {
            return { mouseX, mouseY };
        }

        auto editor = app->GetEditor();
        se::ui::Rect viewportRect = editor->GetViewportRect();
        math::IntVec2 renderTargetSize = render::Renderer::Get<render::Renderer>()->GetFrameBufferSize(editor->GetFrameBuffer());
        math::Vec2 relative = math::Vec2(static_cast<float>(mouseX - viewportRect.topLeft.x) / viewportRect.size.x,
                                         static_cast<float>(mouseY - viewportRect.topLeft.y) / viewportRect.size.y);

        return relative * math::Vec2(renderTargetSize) * app->GetWindow()->GetContentScale();
    }

    bool PosWithinViewport(int mouseX,
                           int mouseY)
    {
        auto app = Application::Get();
        if (!app->HasEditorUI())
        {
            return true;
        }

        auto editor = app->GetEditor();
        se::ui::Rect viewportRect = editor->GetViewportRect();
        return mouseX <= viewportRect.topLeft.x + viewportRect.size.x &&
               mouseY <= viewportRect.topLeft.y + viewportRect.size.y &&
               mouseX >= viewportRect.topLeft.x &&
               mouseY >= viewportRect.topLeft.y;
    }

    geo::Ray GetEditorMouseRay(const input::InputComponent* inputComp, const camera::ActiveCameraComponent* cameraComp)
    {
        const auto viewportRect = Application::Get()->GetEditor()->GetViewportRect();
        const auto mousePos = GetViewportRelativeMousePosition(inputComp->mouseX, inputComp->mouseY, viewportRect.topLeft);
        const math::Vec3 mouseRay = math::util::ScreenRay(mousePos
                                                                        , cameraComp->pos
                                                                        , cameraComp->view
                                                                        , cameraComp->proj
                                                                        , math::Vec4(0.f,
                                                                                     0.f,
                                                                                     static_cast<float>(viewportRect.size.x),
                                                                                     static_cast<float>(viewportRect.size.y)));
        return geo::Ray(cameraComp->pos, mouseRay);
    }
}
