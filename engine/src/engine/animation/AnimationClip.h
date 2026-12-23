#pragma once

#include "spark.h"
#include "Skeleton.h"

namespace se::animation
{
    struct AnimationClip : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::string name = {};

        SPARK_MEMBER(Serialized)
        float duration = 0.f;

        SPARK_MEMBER(Serialized)
        float sampleRate = 30.f;

        SPARK_MEMBER(Serialized)
        std::vector<BoneTransform> samples = {};
    };
}
