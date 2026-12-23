#pragma once
#include "engine/reflect/Reflect_fwd.h"

namespace se::animation
{
    SPARK_ENUM()
    enum class AnimationBlendMode
    {
        Override,
        Additive,
    };
}
