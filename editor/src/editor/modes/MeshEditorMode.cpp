#include "MeshEditorMode.h"

#include "engine/asset/mesh/Model.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/preview/PreviewSceneUtil.h"
#include "engine/render/util/SkinningUtil.h"

namespace se::editor::modes
{
    static const math::Vec3 CameraDirection = { 1.f, 0.7f, 1.f };

    static std::pair<math::Vec3, float> GetBoundingSphere(const asset::StaticMesh& mesh)
    {
        if (mesh.vertices.empty())
        {
            return { math::Vec3(0.f, 0.f, 0.f), 1.f };
        }

        math::Vec3 boundsMin = mesh.vertices.front();
        math::Vec3 boundsMax = mesh.vertices.front();
        for (const auto& vertex : mesh.vertices)
        {
            boundsMin = math::Min(boundsMin, vertex);
            boundsMax = math::Max(boundsMax, vertex);
        }
        return { (boundsMin + boundsMax) / 2.f, std::max(math::Magnitude(boundsMax - boundsMin) / 2.f, 0.001f) };
    }

    static void ApplyModelMaterial(render::preview::PreviewScene& scene, const asset::AssetReference<render::Material>& reference, const bool skinned)
    {
        if (scene.meshes.empty() || !reference.IsSet())
        {
            return;
        }

        const auto& material = reference.GetAsset();
        if (material && render::util::MaterialUsesSkinning(*material) == skinned)
        {
            scene.meshes.front().materialInstance = std::make_shared<render::MaterialInstance>(reference);
        }
    }

    static ui::AssetOutlineItem CreateBoneItem(const animation::Skeleton& bones, const int index)
    {
        ui::AssetOutlineItem item = { .name = bones[index].name, .icon = "/engine_assets/textures/editor_bone.sass" };
        for (int child = 0; child < static_cast<int>(bones.size()); ++child)
        {
            if (bones[child].parent == index)
            {
                item.children.push_back(CreateBoneItem(bones, child));
            }
        }
        return item;
    }

    std::optional<render::preview::PreviewScene> MeshEditorMode::CreateScene()
    {
        if (m_Asset->GetReflectType() == asset::SkinnedModel::GetReflection())
        {
            auto& model = *std::static_pointer_cast<asset::SkinnedModel>(m_Asset);
            auto scene = render::preview::CreateSkinnedModelPreviewScene(model);
            ApplyModelMaterial(scene, model.GetMaterialReference(), true);
            return scene;
        }

        auto& model = *std::static_pointer_cast<asset::Model>(m_Asset);
        auto scene = render::preview::CreateModelPreviewScene(model);
        ApplyModelMaterial(scene, model.GetMaterialReference(), false);
        return scene;
    }

    std::optional<ui::AssetOutlineItem> MeshEditorMode::CreateOutline()
    {
        const auto& mesh = GetMesh();
        ui::AssetOutlineItem root = { .name = m_Asset->GetName(), .icon = "/engine_assets/textures/editor_model.sass" };
        root.children.push_back({
            .name = std::format("Mesh ({} triangles)", mesh.indices.size() / 3),
            .icon = "/engine_assets/textures/editor_mesh.sass"
        });

        if (m_Asset->GetReflectType() == asset::SkinnedModel::GetReflection())
        {
            const auto& bones = std::static_pointer_cast<asset::SkinnedModel>(m_Asset)->GetBones();
            for (int i = 0; i < static_cast<int>(bones.size()); ++i)
            {
                if (bones[i].parent < 0)
                {
                    root.children.push_back(CreateBoneItem(bones, i));
                }
            }
        }

        return root;
    }

    math::Vec3 MeshEditorMode::GetCameraPos() const
    {
        const auto [center, radius] = GetBoundingSphere(GetMesh());
        return center + math::Normalized(CameraDirection) * (radius * 2.9f);
    }

    math::Vec3 MeshEditorMode::GetCameraRot() const
    {
        const math::Vec3 forward = math::Normalized(CameraDirection) * -1.f;
        return { std::asin(forward.y), std::atan2(forward.x, forward.z), 0.f };
    }

    const asset::StaticMesh& MeshEditorMode::GetMesh() const
    {
        if (m_Asset->GetReflectType() == asset::SkinnedModel::GetReflection())
        {
            return std::static_pointer_cast<asset::SkinnedModel>(m_Asset)->GetMesh();
        }
        return std::static_pointer_cast<asset::Model>(m_Asset)->GetMesh();
    }
}
