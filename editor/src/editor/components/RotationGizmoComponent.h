#pragma once 

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/ecs/Signal.h"
#include "engine/geo/OBB.h"
#include "engine/math/math.h"
#include "engine/render/ResourceHandle.h"

namespace se::editor::components 
{
    SPARK_ENUM()
    enum class RotationAxis
    {
        X,
        Y,
        Z
    };

    struct RotationGizmoComponent : ecs::Component
    {
        SPARK_COMPONENT(EditorOnly)

        math::Vec4 color = {};
        math::Vec4 selectedColor = {};
        RotationAxis axis = RotationAxis::X;
        math::Vec3 initialClickPos = {};
        bool wasHovered = true;
        bool wasMouseDown = false;
        bool mouseDown = false;
        bool hasSetVisualisationDir = false;
        float visualisationDir = 0.f;
        ecs::Signal<float> onRotate = {};
        ecs::Signal<> onBeginRotate = {};
        ecs::Signal<> onFinishRotate = {};

        render::VertexBufferHandle quarterVertBuffer = {};
        render::IndexBufferHandle quarterIndexBuffer = {};
        geo::OBB quarterOBB = {};

        render::VertexBufferHandle fullVertBuffer = {};
        render::IndexBufferHandle fullIndexBuffer = {};
        geo::OBB fullOBB = {};
    };
}