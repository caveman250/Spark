#pragma once

#include "PreviewScene.h"
#include "engine/asset/mesh/Model.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/asset/texture/Texture.h"
#include "engine/ecs/Prefab.h"
#include "engine/particles/ParticleSystem.h"

namespace se::render::preview
{
    PreviewScene CreateModelPreviewScene(asset::Model& model);
    PreviewScene CreateSkinnedModelPreviewScene(asset::SkinnedModel& model);
    std::optional<PreviewScene> CreateMaterialPreviewScene(const std::shared_ptr<MaterialInstance>& materialInstance);
    bool IsShaderPreviewLit(const asset::Shader& shader);
    std::shared_ptr<MaterialInstance> CreateShaderPreviewInstance(const std::shared_ptr<asset::Shader>& shader);
    PreviewScene CreateTexturePreviewScene(const std::shared_ptr<asset::Texture>& texture);
    PreviewScene CreatePrefabPreviewScene(const ecs::Prefab& prefab, std::vector<std::string>& outDependencies);
    PreviewScene CreateParticlePreviewScene(const particles::ParticleSystem& system, std::vector<std::string>& outDependencies);
    PreviewScene CreateScenePreviewScene(const std::string& scenePath, std::vector<std::string>& outDependencies);
}
