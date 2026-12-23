#pragma once

#include "spark.h"
#include "engine/animation/AnimationBlendMode.h"
#include "engine/animation/AnimationClip.h"
#include "engine/animation/Skeleton.h"

namespace se::animation::util
{
    struct PoseLayer
    {
        const AnimationClip* clip = nullptr;
        float time = 0.f;
        float weight = 1.f;
        AnimationBlendMode blendMode = AnimationBlendMode::Override;
    };

    void EvaluatePose(const Skeleton& bones,
                      const std::vector<PoseLayer>& layers,
                      std::vector<math::Mat4>& outSkinMatrices);
}
