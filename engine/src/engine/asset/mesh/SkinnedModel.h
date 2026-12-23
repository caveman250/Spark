#pragma once

#include "spark.h"
#include "SkinnedMesh.h"
#include "engine/asset/Asset.h"
#include "engine/asset/AssetReference.h"
#include "engine/animation/AnimationClip.h"
#include "engine/animation/Skeleton.h"
#include "engine/render/Material.h"
#include "engine/render/ResourceHandle.h"

namespace ofbx
{
    struct IScene;
}

namespace se::asset
{
    namespace meta
    {
        class ModelMetaData;
    }

    class SkinnedModel : public Asset
    {
        SPARK_CLASS()

        static constexpr size_t MaxBones = 64;

        SkinnedModel() = default;
        SkinnedModel(const SkinnedModel& other);

        std::shared_ptr<meta::MetaData> CreateMetaData() const override;
        bool UsesMetaData() const override { return true; }
        std::string GetSourceFileExtension() const override { return ".fbx"; }

        static bool IsSkinned(const ofbx::IScene* fbxScene);
        static std::shared_ptr<SkinnedModel> FromFBX(const ofbx::IScene* fbxScene, const std::shared_ptr<meta::ModelMetaData>& meta);

        const SkinnedMesh& GetMesh() const { return m_Mesh; }
        const animation::Skeleton& GetBones() const { return m_Bones; }
        const std::vector<animation::AnimationClip>& GetClips() const { return m_Clips; }
        const animation::AnimationClip* FindClip(const std::string& name) const;
        bool HasMaterial() const { return m_Material.IsSet(); }
        const asset::AssetReference<render::Material>& GetMaterialReference() const { return m_Material; }

        const render::VertexBufferHandle& GetVertexBuffer();
        const render::IndexBufferHandle& GetIndexBuffer();
        void SetBuffers(const render::VertexBufferHandle& vertexBuffer, const render::IndexBufferHandle& indexBuffer);
        std::mutex& GetBufferMutex() { return m_BufferMutex; }
    private:
        SPARK_MEMBER(Serialized)
        SkinnedMesh m_Mesh;

        SPARK_MEMBER(Serialized)
        animation::Skeleton m_Bones;

        SPARK_MEMBER(Serialized)
        std::vector<animation::AnimationClip> m_Clips;

        SPARK_MEMBER(Serialized)
        AssetReference<render::Material> m_Material;

        std::mutex m_BufferMutex = {};
        render::VertexBufferHandle m_VertexBuffer = {};
        render::IndexBufferHandle m_IndexBuffer = {};
    };
}
