#pragma once

#include "spark.h"
#include "engine/animation/AnimationBlendMode.h"
#include "engine/ecs/Component.h"

namespace se::ecs::components
{
    struct AnimationClipName : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        std::string name = {};
    };

    struct AnimationLayer : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        AnimationClipName clip = {};

        SPARK_MEMBER(Serialized)
        animation::AnimationBlendMode blendMode = animation::AnimationBlendMode::Override;

        SPARK_MEMBER(Serialized)
        float weight = 1.f;

        SPARK_MEMBER(Serialized)
        float speed = 1.f;

        SPARK_MEMBER(Serialized)
        bool loop = true;

        SPARK_MEMBER(Serialized)
        bool playing = true;

        SPARK_MEMBER(Serialized)
        float time = 0.f;
    };

    struct AnimatorComponent : Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        std::vector<AnimationLayer> layers = {};
    };
}
