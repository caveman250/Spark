#include "InputSystem.h"

#include "InputComponent.h"
#include "engine/profiling/Profiler.h"

namespace se::input
{
    ecs::SystemDeclaration InputSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("Input System")
            .WithSingletonComponent<InputComponent>();
    }

    void InputSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("InputSystem::OnUpdate");

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, true, [](const ecs::SystemUpdateData& updateData)
        {
            auto* inputComp = updateData.GetSingletonComponent<InputComponent>();

            inputComp->mouseDeltaX = inputComp->mouseX - inputComp->lastMouseX;
            inputComp->mouseDeltaY = inputComp->mouseY - inputComp->lastMouseY;

            inputComp->lastMouseX = inputComp->mouseX;
            inputComp->lastMouseY = inputComp->mouseY;
        });
    }
}
