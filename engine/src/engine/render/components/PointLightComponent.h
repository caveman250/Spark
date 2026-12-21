#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/ecs/Component.h"
#include "engine/render/IndexBuffer.h"
#include "engine/render/VertexBuffer.h"
#include "engine/render/MaterialInstance.h"

namespace se::render::components
{
    struct PointLightComponent : ecs::Component
    {
        SPARK_COMPONENT()

        SPARK_MEMBER(Serialized)
        math::Vec3 color = { 1.f };

        SPARK_MEMBER(Serialized)
        float power = 5.f;

        SPARK_MEMBER(Serialized)
        bool castShadow = false;

#if SPARK_EDITOR
        std::shared_ptr<MaterialInstance> iconMaterial = {};
        std::shared_ptr<VertexBuffer> vertBuffer = {};
        std::shared_ptr<IndexBuffer> indexBuffer = {};
#endif
    };
}
