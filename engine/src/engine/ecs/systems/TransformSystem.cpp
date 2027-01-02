#include "TransformSystem.h"

#include "spark.h"
#include "engine/profiling/Profiler.h"
#include "engine/Application.h"
#include "engine/ecs/components/TransformComponent.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/math/Mat4.h"

using namespace se;
using namespace se::ecs::components;

namespace se::ecs::systems
{
    SystemDeclaration TransformSystem::GetSystemDeclaration()
    {
        return SystemDeclaration("TransformSystem")
                .WithComponent<TransformComponent>();
    }

    void TransformSystem::OnFixedUpdate(const QueryResults& results)
    {
        OnUpdate(results);
    }

    void TransformSystem::OnSimulate(const QueryResults& results)
    {
        OnUpdate(results);
    }

    void TransformSystem::OnUpdate(const QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("TransformSystem::OnUpdate");

        ForEachArcheType(results, UpdateMode::MultiThreaded, false, [](const SystemUpdateData& updateData)
        {
            auto* transform = updateData.GetComponentArray<TransformComponent>();

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                auto& trans = transform[i];
                trans.transform = Translation(trans.pos);
                trans.transform = trans.transform * AxisAngle(math::Vec3(1.0f, 0.0f, 0.0f), trans.rot.x);
                trans.transform = trans.transform * AxisAngle(math::Vec3(0.0f, 1.0f, 0.0f), trans.rot.y);
                trans.transform = trans.transform * AxisAngle(math::Vec3(0.0f, 0.0f, 1.0f), trans.rot.z);
                trans.transform = trans.transform *  Scale(trans.scale);
            }
        });
    }
}
