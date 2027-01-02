#include "AssetTypeUtil.h"

#include "editor/ui/Style.h"
#include "editor/ui/properties/util/PropertyUtil.h"
#include "engine/asset/font/Font.h"
#include "engine/asset/mesh/Model.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/asset/shader/GraphShader.h"
#include "engine/asset/texture/Texture.h"
#include "engine/ecs/Prefab.h"
#include "engine/ecs/SceneSaveData.h"
#include "engine/particles/ParticleSystem.h"
#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"

namespace se::editor::ui::util
{
    static AssetTypeInfo CreateInfo(const std::string& name, const math::Vec3& colour, const std::string& icon)
    {
        return {
            .name = name,
            .colour = colour,
            .icon = std::format("/engine_assets/textures/editor_{}.sass", icon),
            .largeIcon = std::format("/engine_assets/textures/editor_large_{}.sass", icon)
        };
    }

    AssetTypeInfo GetAssetTypeInfo(const reflect::Type* type)
    {
        static const std::unordered_map<const reflect::Type*, AssetTypeInfo> s_Infos =
        {
            { ecs::SceneSaveData::GetReflection(), CreateInfo("Scene", style::SceneColour, "scene") },
            { ecs::Prefab::GetReflection(), CreateInfo("Prefab", style::PrefabColour, "prefab") },
            { render::Material::GetReflection(), CreateInfo("Material", style::MaterialColour, "material") },
            { render::MaterialInstance::GetReflection(), CreateInfo("Material Instance", style::MaterialColour, "material") },
            { asset::Model::GetReflection(), CreateInfo("Model", style::ModelColour, "model") },
            { asset::SkinnedModel::GetReflection(), CreateInfo("Skinned Model", style::ModelColour, "model") },
            { asset::Texture::GetReflection(), CreateInfo("Texture", style::TextureColour, "texture") },
            { particles::ParticleSystem::GetReflection(), CreateInfo("Particle System", style::ParticlesColour, "particles") },
            { asset::Shader::GetReflection(), CreateInfo("Shader", style::ShaderColour, "shader") },
            { asset::GraphShader::GetReflection(), CreateInfo("Graph Shader", style::ShaderColour, "shader_graph") },
            { asset::Font::GetReflection(), CreateInfo("Font", style::FontColour, "font") }
        };

        if (const auto it = s_Infos.find(type); it != s_Infos.end())
        {
            return it->second;
        }

        const std::string typeName = type ? type->GetTypeName(nullptr) : std::string("File");
        return CreateInfo(properties::util::GetDisplayName(std::string_view(typeName).substr(typeName.rfind(':') + 1)), style::SecondaryTextColour, "file");
    }

    AssetTypeInfo GetFolderTypeInfo()
    {
        return CreateInfo("Folder", style::FolderColour, "folder");
    }
}
