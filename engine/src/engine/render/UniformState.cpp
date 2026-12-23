#include "UniformState.h"

#include "MaterialInstancePlatformResources.h"
#include "MaterialState.h"
#include "Renderer.h"
#include "engine/profiling/Profiler.h"

namespace se::render
{
    UniformState::UniformState(const UniformStorage& uniforms)
        : m_Uniforms(uniforms)
    {
    }

    UniformState::~UniformState()
    {
        if (m_PlatformResources)
        {
            m_PlatformResources->DestroyPlatformResources();
        }
    }

    void UniformState::Bind(MaterialState& material, const VertexBuffer& vb)
    {
        SPARK_PROFILE_FUNCTION();

        material.Bind(vb);

        const bool lit = material.GetRenderState().lit;
        if (lit && material.GetCachedLightSetup() != m_CachedLightSetup)
        {
            if (m_PlatformResources)
            {
                m_PlatformResources->DestroyPlatformResources();
                m_PlatformResources.reset();
            }
            m_CachedLightSetup = material.GetCachedLightSetup();
        }

        if (!m_PlatformResources)
        {
            m_PlatformResources = MaterialInstancePlatformResources::Create(material);
            m_Uniforms.MarkStale();
        }

        if (m_Uniforms.IsStale())
        {
            SPARK_PROFILE_BEGIN_BLOCK("Apply Uniforms");
            m_Uniforms.Apply(*m_PlatformResources, material);
        }

        m_PlatformResources->Bind(vb);

        if (lit)
        {
            Renderer::Get<Renderer>()->BindSharedUniforms(material, vb);
        }
    }
}
