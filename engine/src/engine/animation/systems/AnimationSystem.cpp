#include "spark.h"

#include "AnimationSystem.h"
#include "engine/Application.h"
#include "engine/animation/util/PoseUtil.h"
#include "engine/ecs/components/AnimatorComponent.h"
#include "engine/ecs/components/SkinnedMeshComponent.h"
#include "engine/ecs/util/SystemUtil.h"
#include "engine/render/systems/SkinnedMeshUpdateSystem.h"

using namespace se;
using namespace se::ecs::components;

namespace se::animation::systems
{
    static void AdvanceTime(const AnimationClip& clip,
                            const float deltaTime,
                            const bool loop,
                            float& time,
                            bool& playing)
    {
        if (!playing)
        {
            return;
        }

        time += deltaTime;
        if (clip.duration <= 0.f)
        {
            time = 0.f;
        }
        else if (loop)
        {
            time = std::fmod(time, clip.duration);
            if (time < 0.f)
            {
                time += clip.duration;
            }
        }
        else if (time >= clip.duration || time < 0.f)
        {
            time = std::clamp(time, 0.f, clip.duration);
            playing = false;
        }
    }

    ecs::SystemDeclaration AnimationSystem::GetSystemDeclaration()
    {
        return ecs::SystemDeclaration("AnimationSystem")
                    .WithComponent<AnimatorComponent>()
                    .WithComponent<SkinnedMeshComponent>()
                    .WithDependency<render::systems::SkinnedMeshUpdateSystem>();
    }

    void AnimationSystem::OnUpdate(const ecs::QueryResults& results)
    {
        SPARK_PROFILE_BEGIN_BLOCK("AnimationSystem::OnUpdate");
        const float deltaTime = Application::Get()->GetWorld()->Paused() ? 0.f : Application::Get()->GetDeltaTime();

        ecs::ForEachArcheType(results, ecs::UpdateMode::SingleThreaded, false, [deltaTime](const ecs::SystemUpdateData& updateData)
        {
            auto* animators = updateData.GetComponentArray<AnimatorComponent>();
            auto* meshes = updateData.GetComponentArray<SkinnedMeshComponent>();

            for (size_t i = 0; i < updateData.GetEntities().size(); ++i)
            {
                auto& animator = animators[i];
                auto& mesh = meshes[i];
                if (!mesh.model.IsSet() || !mesh.model.GetAsset())
                {
                    continue;
                }

                const auto& model = mesh.model.GetAsset();
                std::vector<util::PoseLayer> layers;
                for (auto& layer : animator.layers)
                {
                    const AnimationClip* layerClip = model->FindClip(layer.clip.name);
                    if (!layerClip)
                    {
                        continue;
                    }

                    AdvanceTime(*layerClip, deltaTime * layer.speed, layer.loop, layer.time, layer.playing);
                    layers.push_back({ layerClip, layer.time, layer.weight, layer.blendMode });
                }

                util::EvaluatePose(model->GetBones(), layers, mesh.boneMatrices);
            }
        });
    }
}
