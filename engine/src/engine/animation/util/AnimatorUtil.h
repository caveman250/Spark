#pragma once

#include "spark.h"
#include "engine/animation/AnimationBlendMode.h"

namespace se::ecs::components
{
    struct AnimatorComponent;
}

namespace se::animation::util
{
    void Play(ecs::components::AnimatorComponent& animator,
              size_t index,
              const std::string& clipName,
              bool looping = true,
              AnimationBlendMode blendMode = AnimationBlendMode::Override);
}
