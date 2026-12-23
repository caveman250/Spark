#pragma once

#include "LightSetup.h"
#include "UniformStorage.h"

namespace se::render
{
    class MaterialInstancePlatformResources;
    class MaterialState;
    class VertexBuffer;

    class UniformState
    {
    public:
        explicit UniformState(const UniformStorage& uniforms);
        ~UniformState();

        void Bind(MaterialState& material, const VertexBuffer& vb);
        UniformStorage& GetUniforms() { return m_Uniforms; }

    private:
        void ApplyLights();

        UniformStorage m_Uniforms;
        LightSetup m_CachedLightSetup = {};
        std::shared_ptr<MaterialInstancePlatformResources> m_PlatformResources = nullptr;
    };
}
