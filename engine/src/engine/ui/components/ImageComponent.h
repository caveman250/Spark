#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/render/MaterialInstance.h"
#include "engine/render/ResourceHandle.h"
#include "engine/ui/Rect.h"
#include "engine/asset/AssetReference.h"
#include "engine/asset/texture/Texture.h"

namespace se::ui::components
{
    struct ImageComponent : ecs::Component
    {
        SPARK_WIDGET_COMPONENT()

        SPARK_MEMBER(Serialized)
        asset::AssetReference<asset::Texture> texture = {};

        std::shared_ptr<render::MaterialInstance> materialInstance = {};
        render::VertexBufferHandle vertBuffer = {};
        render::IndexBufferHandle indexBuffer = {};
        Rect lastRect = {};
        float lastContentScale = 0.f;
        std::string lastTexturePath = {};
        const render::MaterialInstance* lastMaterialInstance = nullptr;
    };
}