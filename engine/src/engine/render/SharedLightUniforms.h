#pragma once

#include "LightSetup.h"
#include "UniformStorage.h"

namespace se::render
{
    class MaterialInstancePlatformResources;
    class MaterialState;
    class VertexBuffer;

    class SharedLightUniforms
    {
    public:
        ~SharedLightUniforms();

        void Update(const LightSetup& lightSetup);
        const MaterialInstancePlatformResources* Bind(const MaterialState& material,
                                                      const VertexBuffer& vb,
                                                      const MaterialInstancePlatformResources* bound);

    private:
        struct Buffer
        {
            std::shared_ptr<MaterialInstancePlatformResources> resources = nullptr;
            uint64_t revision = 0;
        };

        template <typename T, typename Light, typename Getter>
        bool SetLightUniform(const char* name, const std::vector<Light>& lights, Getter getter);

        UniformStorage m_Values = {};
        uint64_t m_Revision = 1;
        std::map<std::string, Buffer> m_Buffers = {};
    };
}
