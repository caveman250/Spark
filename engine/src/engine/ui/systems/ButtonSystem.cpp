#include "engine/ui/util/WidgetUtil.h"
#include "ButtonSystem.h"

#include "spark.h"
#include "UIMouseInputSystem.h"
#include "engine/Application.h"
#include "engine/profiling/Profiler.h"
#include "engine/render/MaterialInstance.h"
#include "engine/time/TimeUtil.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/components/MouseInputComponent.h"

using namespace se;
using namespace se::ecs::components;

namespace se::ui::systems
{
    ecs::SystemDeclaration ButtonSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Button System")
                    .WithComponent<components::ButtonComponent>()
                    .WithComponent<components::ImageComponent>()
                    .WithComponent<const ui::components::MouseInputComponent>()
                    .WithComponent<const ui::components::WidgetComponent>()
                    .WithSingletonComponent<const input::InputComponent>()
                    .WithDependency<UIMouseInputSystem>();
    }

    void ButtonSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("ButtonSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::MultiThreaded, false, [](const ecs::SystemUpdateData& updateData)
        {
            const auto& entities = updateData.GetEntities();
            auto* buttons = updateData.GetComponentArray<components::ButtonComponent>();
            auto* images = updateData.GetComponentArray<components::ImageComponent>();
            const auto* mouseEventComps = updateData.GetComponentArray<const components::MouseInputComponent>();
            const auto* widgets = updateData.GetComponentArray<const components::WidgetComponent>();
            const auto* inputComp = updateData.GetSingletonComponent<const input::InputComponent>();

            for (size_t i = 0; i < entities.size(); ++i)
            {
                [[maybe_unused]] const auto& entity = entities[i];
                auto& button = buttons[i];
                auto& image = images[i];
                const auto& mouseEventComp = mouseEventComps[i];
                const auto& widget = widgets[i];

                if (!util::IsWidgetUpdateEnabled(widget))
                {
                    continue;
                }

                if (!image.materialInstance && !button.material)
                {
                    static auto material = std::make_shared<render::Material>(
                    std::vector{ asset::AssetReference<asset::Shader>("/engine_assets/shaders/ui.sass") },
                    std::vector{ asset::AssetReference<asset::Shader>("/engine_assets/shaders/alpha_texture.sass") });
                    auto rs = render::RenderState();
                    rs.srcBlend = render::BlendMode::SrcAlpha;
                    rs.dstBlend = render::BlendMode::OneMinusSrcAlpha;
                    material->SetRenderState(rs);

                    image.materialInstance = std::make_shared<render::MaterialInstance>(material);
                    image.materialInstance->SetUniform("Texture", 1, &button.image);
                }

    #if SPARK_EDITOR
                auto editor = Application::Get()->GetEditor();
                if (editor->InGameMode() || *entity.scene == editor->GetEditorScene())
#endif
                {
                    if (button.pressed && inputComp->mouseButtonStates[static_cast<int>(button.pressedButton)] != input::KeyState::Down)
                    {
                        button.pressed = false;
                    }

                    for (const auto& mouseEvent : mouseEventComp.mouseEvents)
                    {
                        if (mouseEvent.button == input::MouseButton::None)
                        {
                            continue;
                        }

                        if (mouseEvent.state == input::KeyState::Down)
                        {
                            button.pressed = true;
                            button.pressedButton = mouseEvent.button;
                        }
                        else if (mouseEvent.state == input::KeyState::Up)
                        {
                            button.pressed = false;
                        }
                    }

                    button.hovered = !button.pressed && mouseEventComp.hovered;
                }

                asset::AssetReference<asset::Texture>* desiredTexture = nullptr;
                if (button.material)
                {
                    const auto& stateMaterial = button.hovered ? button.hoveredMaterial : button.pressedMaterial;
                    image.materialInstance = (button.hovered || button.pressed) && stateMaterial ? stateMaterial : button.material;
                }
                else if (button.hovered)
                {
                    desiredTexture = &button.hoveredImage;
                }
                else if (button.pressed)
                {
                    desiredTexture = &button.pressedImage;
                }
                else if (!button.pressed && !button.hovered)
                {
                    desiredTexture = &button.image;
                }

                if (!button.material && SPARK_VERIFY(desiredTexture))
                {
                    auto* currentTexture = image.materialInstance->GetUniform<asset::AssetReference<asset::Texture>>("Texture");
                    if (*currentTexture != *desiredTexture)
                    {
                        image.materialInstance->SetUniform("Texture", 1, desiredTexture);
                    }
                }

                if (button.pressed && !button.lastPressed)
                {
                    button.pressedPosition = { inputComp->mouseX, inputComp->mouseY };
                    button.onPressed.Broadcast(button.pressedButton);

                    auto now = time::Now();
                    if (now - button.timePressed < 400)
                    {
                        button.onDoubleClick.Broadcast(button.pressedButton);
                        button.lastPressWasDoubleClick = true;
                    }
                    else
                    {
                        button.lastPressWasDoubleClick = false;
                    }

                    button.timePressed = now;
                }

                if (button.pressed && !button.isDragging)
                {
                    math::IntVec2 mousePos = { inputComp->mouseX, inputComp->mouseY };

                    if (math::MagnitudeSquared(mousePos - button.pressedPosition) > 20 * 20)
                    {
                        button.isDragging = true;
                        button.onDragged.Broadcast(button.pressedButton);
                    }
                }

                if (!button.pressed && button.lastPressed && !button.isDragging)
                {
                    button.onReleased.Broadcast(button.pressedButton, button.lastPressWasDoubleClick);
                }

                button.lastHovered = button.hovered;
                button.lastPressed = button.pressed;
                button.isDragging &= button.pressed;
            }
        });
    }
}
