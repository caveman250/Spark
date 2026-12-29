#pragma once

#include "PreviewScene.h"
#include "engine/asset/mesh/Model.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/asset/texture/Texture.h"
#include "engine/ecs/Prefab.h"
#include "engine/particles/ParticleSystem.h"
#include "engine/ui/components/CodeEditorComponent.h"
#include "engine/ui/components/NodeGraphComponent.h"

namespace se::render::preview
{
    PreviewScene CreateModelPreviewScene(asset::Model& model);
    PreviewScene CreateSkinnedModelPreviewScene(asset::SkinnedModel& model);
    std::optional<PreviewScene> CreateMaterialPreviewScene(const std::shared_ptr<MaterialInstance>& materialInstance);
    PreviewScene CreateNodeGraphPreviewScene(ui::components::NodeGraphComponent& graph, const math::IntVec2& size);
    PreviewScene CreateCodeEditorPreviewScene(ui::components::CodeEditorComponent& editor, const math::IntVec2& size);
    PreviewScene CreateTexturePreviewScene(const std::shared_ptr<asset::Texture>& texture);
    PreviewScene CreatePrefabPreviewScene(const ecs::Prefab& prefab, std::vector<std::string>& outDependencies);
    PreviewScene CreateParticlePreviewScene(const particles::ParticleSystem& system, std::vector<std::string>& outDependencies);
    PreviewScene CreateScenePreviewScene(const std::string& scenePath, std::vector<std::string>& outDependencies);
}
