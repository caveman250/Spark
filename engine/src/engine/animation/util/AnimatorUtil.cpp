#include "AnimatorUtil.h"

#include "engine/ecs/components/AnimatorComponent.h"

namespace se::animation::util
{
    void Play(ecs::components::AnimatorComponent& animator,
              const size_t index,
              const std::string& clipName,
              const bool looping,
              const AnimationBlendMode blendMode)
    {
        if (animator.layers.size() <= index)
        {
            animator.layers.resize(index + 1);
        }

        ecs::components::AnimationLayer& layer = animator.layers[index];
        layer.clip.name = clipName;
        layer.blendMode = blendMode;
        layer.loop = looping;
        layer.playing = true;
        layer.time = 0.f;
    }
}
