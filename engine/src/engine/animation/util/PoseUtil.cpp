#include "PoseUtil.h"

namespace se::animation::util
{
    static math::Vec3 Lerp(const math::Vec3& from, const math::Vec3& to, const float alpha)
    {
        return { from.x + (to.x - from.x) * alpha, from.y + (to.y - from.y) * alpha, from.z + (to.z - from.z) * alpha };
    }

    static BoneTransform Blend(const BoneTransform& from, const BoneTransform& to, const float alpha)
    {
        BoneTransform ret;
        ret.position = Lerp(from.position, to.position, alpha);
        ret.rotation = math::Nlerp(from.rotation, to.rotation, alpha);
        ret.scale = Lerp(from.scale, to.scale, alpha);
        return ret;
    }

    static float ScaleRatio(const float value, const float reference)
    {
        return std::abs(reference) > 1e-6f ? value / reference : 1.f;
    }

    static BoneTransform Add(const BoneTransform& pose,
                                    const BoneTransform& sample,
                                    const BoneTransform& reference,
                                    const float weight)
    {
        const math::Quat delta = math::Multiply(math::Conjugate(reference.rotation), sample.rotation);
        const math::Vec3 ratio = { ScaleRatio(sample.scale.x, reference.scale.x),
                                   ScaleRatio(sample.scale.y, reference.scale.y),
                                   ScaleRatio(sample.scale.z, reference.scale.z) };

        BoneTransform ret;
        ret.position = { pose.position.x + (sample.position.x - reference.position.x) * weight,
                         pose.position.y + (sample.position.y - reference.position.y) * weight,
                         pose.position.z + (sample.position.z - reference.position.z) * weight };
        ret.rotation = math::Multiply(pose.rotation, math::Nlerp({}, delta, weight));
        ret.scale = { pose.scale.x * (1.f + (ratio.x - 1.f) * weight),
                      pose.scale.y * (1.f + (ratio.y - 1.f) * weight),
                      pose.scale.z * (1.f + (ratio.z - 1.f) * weight) };
        return ret;
    }

    static size_t FrameCount(const AnimationClip* clip, const size_t boneCount)
    {
        return clip && boneCount > 0 ? clip->samples.size() / boneCount : 0;
    }

    static BoneTransform Sample(const AnimationClip& clip, const size_t boneCount, const size_t bone, const float time)
    {
        const size_t frameCount = FrameCount(&clip, boneCount);
        const float position = std::clamp(time * clip.sampleRate, 0.f, static_cast<float>(frameCount - 1));
        const size_t frame = static_cast<size_t>(position);
        const size_t nextFrame = std::min(frame + 1, frameCount - 1);
        return Blend(clip.samples[frame * boneCount + bone],
                     clip.samples[nextFrame * boneCount + bone],
                     position - static_cast<float>(frame));
    }

    void EvaluatePose(const Skeleton& bones,
                      const std::vector<PoseLayer>& layers,
                      std::vector<math::Mat4>& outSkinMatrices)
    {
        const size_t boneCount = bones.size();
        outSkinMatrices.resize(boneCount);

        std::vector<math::Mat4> globals(boneCount);
        for (size_t i = 0; i < boneCount; ++i)
        {
            BoneTransform pose = bones[i].bindLocal;

            for (const PoseLayer& layer : layers)
            {
                if (FrameCount(layer.clip, boneCount) == 0 || layer.weight <= 0.f)
                {
                    continue;
                }

                const BoneTransform sample = Sample(*layer.clip, boneCount, i, layer.time);
                pose = layer.blendMode == AnimationBlendMode::Additive
                    ? Add(pose, sample, layer.clip->samples[i], layer.weight)
                    : Blend(pose, sample, std::min(layer.weight, 1.f));
            }

            const math::Mat4 local = math::ComposeTransform(pose.position, pose.rotation, pose.scale);
            globals[i] = bones[i].parent >= 0 ? globals[bones[i].parent] * local : local;
            outSkinMatrices[i] = globals[i] * bones[i].inverseBind;
        }
    }
}
