#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/ecs/Component.h"
#include "engine/render/ResourceHandle.h"
#include "engine/render/MaterialInstance.h"

namespace se::render::components
{
    struct DirLightComponent : ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        math::Vec3 color;

        SPARK_MEMBER(Serialized)
        bool castShadow;

        FrameBufferHandle shadowMap = {};
        uint64_t shadowMapOwner = 0;
        size_t renderGroup = 0;

#if SPARK_EDITOR
        std::shared_ptr<MaterialInstance> iconMaterial = {};
        VertexBufferHandle vertBuffer = {};
        IndexBufferHandle indexBuffer = {};
        std::shared_ptr<MaterialInstance> guideMaterial = {};
        VertexBufferHandle guideVertBuffer = {};
        IndexBufferHandle guideIndexBuffer = {};
#endif
    };
}
