#include "TransformUtil.h"

#include "engine/ecs/components/TransformComponent.h"

namespace se::ecs::util
{
    math::Mat4 BuildLocalTransform(const components::TransformComponent& transform)
    {
        math::Mat4 local = math::Translation(transform.pos);
        local = local * math::AxisAngle(math::Vec3(1.f, 0.f, 0.f), transform.rot.x);
        local = local * math::AxisAngle(math::Vec3(0.f, 1.f, 0.f), transform.rot.y);
        local = local * math::AxisAngle(math::Vec3(0.f, 0.f, 1.f), transform.rot.z);
        return local * math::Scale(transform.scale);
    }

    math::Mat4 BuildWorldTransform(const components::TransformComponent& transform)
    {
        std::vector<const components::TransformComponent*> hierarchy;
        for (const components::TransformComponent* current = &transform; current; current = current->parent)
        {
            hierarchy.push_back(current);
        }

        math::Mat4 world(1.f);
        for (size_t i = hierarchy.size(); i > 0; --i)
        {
            world = world * BuildLocalTransform(*hierarchy[i - 1]);
        }
        return world;
    }

    math::Vec3 BuildWorldPosition(const components::TransformComponent& transform, const math::Mat4& parentWorldTransform)
    {
        const math::Vec3 worldPosition = parentWorldTransform * math::Vec4(transform.pos, 1.f);
        return worldPosition;
    }
}
