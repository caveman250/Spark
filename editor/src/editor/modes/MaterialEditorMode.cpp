#include "MaterialEditorMode.h"

#include "engine/render/Material.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/preview/PreviewSceneUtil.h"

#include <filesystem>
#include <numbers>

namespace se::editor::modes
{
    static bool HasShaders(const std::vector<asset::AssetReference<asset::Shader>>& shaders)
    {
        return !shaders.empty() && std::ranges::all_of(shaders, [](const auto& shader) { return shader.IsSet(); });
    }

    static ui::AssetOutlineItem CreateShaderItem(const std::string& name, const std::vector<asset::AssetReference<asset::Shader>>& shaders)
    {
        ui::AssetOutlineItem item = { .name = name };
        for (const auto& shader : shaders)
        {
            item.children.push_back({ .name = shader.IsSet() ? std::filesystem::path(shader.GetAssetPath()).stem().string() : "None" });
        }
        return item;
    }

    std::optional<render::preview::PreviewScene> MaterialEditorMode::CreateScene()
    {
        const auto material = GetMaterial();
        m_MaterialPath = material ? material->m_Path : std::string{};
        if (!material || !HasShaders(material->GetVertShaders()) || !HasShaders(material->GetFragShaders()))
        {
            return std::nullopt;
        }

        const auto preview = m_Asset->GetReflectType() == render::MaterialInstance::GetReflection()
            ? std::make_shared<render::MaterialInstance>(*std::static_pointer_cast<render::MaterialInstance>(m_Asset))
            : std::make_shared<render::MaterialInstance>(asset::AssetReference<render::Material>(m_MaterialPath));
        return render::preview::CreateMaterialPreviewScene(preview);
    }

    void MaterialEditorMode::UpdateScene(render::preview::PreviewScene& scene)
    {
        PreviewEditorMode::UpdateScene(scene);

        auto& preview = *scene.meshes.front().materialInstance;
        if (m_Asset->GetReflectType() == render::MaterialInstance::GetReflection())
        {
            std::static_pointer_cast<render::MaterialInstance>(m_Asset)->GetUniforms().ApplyTo(preview.GetUniforms());
        }
        else
        {
            GetMaterial()->GetUniformDefaults().ApplyTo(preview.GetUniforms());
        }
        preview.PushUniforms();
    }

    std::optional<ui::AssetOutlineItem> MaterialEditorMode::CreateOutline() const
    {
        ui::AssetOutlineItem root = { .name = m_Asset->GetName() };
        if (const auto material = GetMaterial())
        {
            root.children.push_back(CreateShaderItem("Vertex Shaders", material->GetVertShaders()));
            root.children.push_back(CreateShaderItem("Fragment Shaders", material->GetFragShaders()));
        }
        return root;
    }

    bool MaterialEditorMode::NeedsRebuild() const
    {
        const auto material = GetMaterial();
        return m_MaterialPath != (material ? material->m_Path : std::string{});
    }

    math::Vec3 MaterialEditorMode::GetCameraRot() const
    {
        return { 0.f, std::numbers::pi_v<float>, 0.f };
    }

    std::shared_ptr<render::Material> MaterialEditorMode::GetMaterial() const
    {
        if (m_Asset->GetReflectType() == render::MaterialInstance::GetReflection())
        {
            return std::static_pointer_cast<render::MaterialInstance>(m_Asset)->GetMaterial();
        }
        return std::static_pointer_cast<render::Material>(m_Asset);
    }
}
