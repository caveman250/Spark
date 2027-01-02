#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/geo/OBB.h"
#include "engine/math/math.h"

namespace se::ecs::components
{
    struct TransformComponent : Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized, Replicated, Predicted, DisplayName("Position"))
        math::Vec3 pos = {};

        SPARK_MEMBER(Serialized, Replicated, Predicted, DisplayName("Rotation"))
        math::Vec3 rot = {};

        SPARK_MEMBER(Serialized, Replicated)
        math::Vec3 scale = math::Vec3(1.f, 1.f, 1.f);

        SPARK_MEMBER()
        math::Mat4 transform = math::Translation(math::Vec3::Max());

        SPARK_MEMBER()
        math::Mat4 worldTransform = math::Translation(math::Vec3::Max());

        SPARK_MEMBER()
        geo::OBB obb = {};

        SPARK_MEMBER()
        const TransformComponent* parent = nullptr;

    private:
    };
}
