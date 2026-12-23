#pragma once

#include "spark.h"
#include "engine/math/math.h"

namespace se::animation
{
    struct BoneTransform : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        math::Vec3 position = {};

        SPARK_MEMBER(Serialized)
        math::Quat rotation = {};

        SPARK_MEMBER(Serialized)
        math::Vec3 scale = { 1.f, 1.f, 1.f };
    };

    struct Bone : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::string name = {};

        SPARK_MEMBER(Serialized)
        int parent = -1;

        SPARK_MEMBER(Serialized)
        math::Mat4 inverseBind = {};

        SPARK_MEMBER(Serialized)
        BoneTransform bindLocal = {};
    };

    using Skeleton = std::vector<Bone>;
}
