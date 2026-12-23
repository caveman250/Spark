#pragma once

#include "spark.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/mesh/SkinnedModel.h"
#include "engine/ecs/Component.h"
#include "engine/geo/OBB.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/ResourceHandle.h"

namespace se::ecs::components
{
    struct SkinnedMeshComponent : Component
    {
        SPARK_COMPONENT()

        SkinnedMeshComponent() = default;
        SkinnedMeshComponent(const SkinnedMeshComponent& other)
        {
            model = other.model.GetAssetPath();
            materialAsset = other.materialAsset.GetAssetPath();
            materialInstanceAsset = other.materialInstanceAsset.GetAssetPath();
            renderLayer = other.renderLayer;
            visible = other.visible;
            if (other.materialInstance)
            {
                materialInstance = std::make_shared<render::MaterialInstance>(*other.materialInstance.get());
            }
            vertexBuffer = other.vertexBuffer;
            indexBuffer = other.indexBuffer;
            obb = other.obb;
            boneMatrices = other.boneMatrices;
        }

        SPARK_MEMBER(Serialized)
        asset::AssetReference<asset::SkinnedModel> model = {};

        SPARK_MEMBER(Serialized)
        asset::AssetReference<render::Material> materialAsset = {};

        SPARK_MEMBER(Serialized)
        asset::AssetReference<render::MaterialInstance> materialInstanceAsset = {};

        SPARK_MEMBER(Serialized)
        int renderLayer = 0;

        SPARK_MEMBER(Serialized)
        bool visible = true;

        SPARK_MEMBER()
        std::shared_ptr<render::MaterialInstance> materialInstance = {};

        std::vector<std::shared_ptr<render::MaterialInstance>> shadowMaterialInstances = {};

        render::VertexBufferHandle vertexBuffer = {};
        render::IndexBufferHandle indexBuffer = {};
        geo::OBB obb = {};
        std::vector<math::Mat4> boneMatrices = {};
    };
}
