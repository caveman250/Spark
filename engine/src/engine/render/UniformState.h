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
        UniformStorage m_Uniforms;
        LightSetup m_CachedLightSetup = {};
#if SPARK_EDITOR
        uint32_t m_MaterialGeneration = 0;
#endif
        std::shared_ptr<MaterialInstancePlatformResources> m_PlatformResources = nullptr;
    };
}
