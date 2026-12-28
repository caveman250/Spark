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
        material.Bind(vb);

        const bool lit = material.GetRenderState().lit;
#if SPARK_EDITOR
        if (m_MaterialGeneration != material.GetGeneration())
        {
            if (m_PlatformResources)
            {
                m_PlatformResources->DestroyPlatformResources();
                m_PlatformResources.reset();
            }
            m_MaterialGeneration = material.GetGeneration();
        }
#endif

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
