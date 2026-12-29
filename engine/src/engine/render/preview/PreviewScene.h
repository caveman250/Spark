#pragma once

#include "spark.h"
#include "engine/math/math.h"
#include "engine/render/IndexRange.h"
#include "engine/render/LightSetup.h"
#include "engine/render/PointLightShadow.h"
#include "engine/render/ResourceHandle.h"

#include <array>

namespace se::render
{
    class MaterialInstance;
}

namespace se::render::preview
{
    struct PreviewCamera
    {
        math::Vec3 pos = {};
        math::Mat4 view = {};
        math::Mat4 proj = {};
    };

    struct PreviewMesh
    {
        VertexBufferHandle vertexBuffer = {};
        IndexBufferHandle indexBuffer = {};
        std::shared_ptr<MaterialInstance> materialInstance = nullptr;
        math::Mat4 transform = math::Mat4(1.f);
        IndexRange indexRange = {};
        bool isUI = false;
        std::vector<math::Mat4> boneMatrices = {};
        std::vector<std::shared_ptr<MaterialInstance>> shadowMaterialInstances = {};
    };

    struct PreviewScene
    {
        PreviewCamera camera = {};
        LightSetup lights = {};
        std::vector<PreviewMesh> meshes = {};
        std::vector<std::array<FrameBufferHandle, PointLightShadowFaceCount>> pointShadowFrameBuffers = {};
        math::Vec4 clearColour = { 0.16f, 0.16f, 0.16f, 1.f };
    };
}
