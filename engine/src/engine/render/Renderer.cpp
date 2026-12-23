#include "Renderer.h"

#include "FrameBuffer.h"
#include "engine/Application.h"
#include "engine/profiling/Profiler.h"

#include "engine/camera/ActiveCameraComponent.h"
#include "opengl/OpenGLRenderer.h"
#include "metal/MetalRenderer.h"
#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "MaterialInstance.h"

namespace se::render
{
    Renderer *Renderer::s_Renderer = nullptr;

    Renderer *Renderer::Create()
    {
#if SPARK_PLATFORM_WINDOWS || SPARK_PLATFORM_LINUX
        s_Renderer = new opengl::OpenGLRenderer();
#elif SPARK_PLATFORM_MAC
        s_Renderer = new metal::MetalRenderer();
#endif
        s_Renderer->Init();
        return s_Renderer;
    }

    void Renderer::Shutdown()
    {
        auto* renderer = std::exchange(s_Renderer, nullptr);
        delete renderer;
    }

    void Renderer::SetLastRenderState(const RenderState &rs)
    {
        m_CachedRenderState = rs;
    }

    void Renderer::AddPointLight(const PointLight &light)
    {
        m_LightsMutex.lock();
        m_LightSetup.pointLights.push_back(light);
        m_LightsMutex.unlock();
    }

    const std::shared_ptr<asset::Texture>& Renderer::GetEmptyPointShadowMap()
    {
        if (!m_EmptyPointShadowMap)
        {
            m_EmptyPointShadowMap = asset::Texture::CreateCube(1, asset::texture::Format::Depth16, asset::texture::Usage::Read);
        }
        return m_EmptyPointShadowMap;
    }

    void Renderer::AddDirLight(const DirLight& light)
    {
        m_LightsMutex.lock();
        m_LightSetup.dirLights.push_back(light);
        m_LightsMutex.unlock();
    }

    void Renderer::Update()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Renderer::Update");
        m_LightSetup.Reset();
        m_DefaultRenderGroup = AllocRenderGroup(render::RenderStage::Main3D, 0);
        Submit<commands::Clear>(true, true, math::Vec4(0.1f, 0.1f, 0.1f, 1.f));
    }

    void Renderer::Render()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Renderer::Render");
        SortDrawCommands();
        ExecuteDrawCommands();
    }

    void Renderer::EndFrame()
    {
        m_RenderGroups.clear();
        m_RenderCommandsArena.Reset();
        m_Resources.CollectGarbage();
    }

    void Renderer::PushScissor(const ui::Rect& rect)
    {
        m_ScissorStack.push_back(rect);
    }

    std::optional<ui::Rect> Renderer::PeekScissor() const
    {
        if (!m_ScissorStack.empty())
        {
            ui::Rect val = m_ScissorStack.back();
            return val;
        }

        return std::nullopt;
    }

    std::optional<ui::Rect> Renderer::PopScissor()
    {
        m_ScissorStack.pop_back();
        return PeekScissor();
    }

    void Renderer::SortDrawCommands()
    {
        SPARK_PROFILE_FUNCTION();
        auto* activeCameraComp = Application::Get()->GetWorld()->GetSingletonComponent<camera::ActiveCameraComponent>();
        for (auto &group: m_RenderGroups)
        {
            std::ranges::stable_sort(group.renderCommands,[activeCameraComp](const auto &lhs, const auto &rhs)
            {
                if (lhs->GetRenderStage() != rhs->GetRenderStage())
                {
                    return lhs->GetRenderStage() < rhs->GetRenderStage();
                }

                const auto& lrs = lhs->GetRenderState();
                const auto& rrs = rhs->GetRenderState();
                if (lrs.srcBlend != BlendMode::One && lrs.dstBlend != BlendMode::Zero &&
                    rrs.srcBlend != BlendMode::One && rrs.dstBlend != BlendMode::Zero)
                {
                    return math::MagnitudeSquared(lhs->GetPos() - activeCameraComp->pos) > math::MagnitudeSquared(rhs->GetPos() - activeCameraComp->pos);
                }

                return lhs->GetRenderState() < rhs->GetRenderState();
            });
        }
    }

    void Renderer::ExecuteDrawCommands()
    {
        SPARK_PROFILE_FUNCTION();
        std::vector<std::shared_ptr<FrameBuffer>> frameBuffers = {};

        SPARK_PROFILE_BEGIN_BLOCK("Sort Draw Calls")
        std::ranges::sort(m_RenderGroups, [](const RenderGroup& lhs, const RenderGroup& rhs)
        {
            if (lhs.stage != rhs.stage)
            {
                return lhs.stage > rhs.stage;
            }

            if (lhs.frameBuffer != rhs.frameBuffer)
            {
                return lhs.frameBuffer < rhs.frameBuffer;
            }

            return lhs.layer < rhs.layer;
        });
        SPARK_PROFILE_END_BLOCK

        SPARK_PROFILE_BEGIN_BLOCK("Prepare framebuffers")
        for (int i = static_cast<int>(m_RenderGroups.size()) - 1; i >= 0; --i)
        {
            const auto frameBuffer = Resolve(m_RenderGroups[i].frameBuffer);
            if (frameBuffer && std::ranges::find(frameBuffers, frameBuffer) == frameBuffers.end())
            {
                frameBuffers.push_back(frameBuffer);
            }
        }

        for (const auto& frameBuffer : frameBuffers)
        {
            frameBuffer->PreRender();
        }
        SPARK_PROFILE_END_BLOCK

        for (int i = static_cast<int>(m_RenderGroups.size()) - 1; i >= 0; --i)
        {
            SPARK_PROFILE_BEGIN_BLOCK("Render Group")
            auto& renderGroup = m_RenderGroups[i];
            m_ActiveRenderGroup = i;
            m_CachedRenderState = {};

            const char* groupName = "Render Group";
            switch (renderGroup.stage)
            {
            case RenderStage::Shadows:
                groupName = "Shadows";
                break;
            case RenderStage::Main3D:
                groupName = "Main3D";
                break;
            case RenderStage::UI:
                groupName = "UI";
                break;
            }
            BeginDebugEvent(groupName);
            const auto frameBuffer = Resolve(renderGroup.frameBuffer);
            if (frameBuffer)
            {
                SPARK_PROFILE_BEGIN_BLOCK("Bind Framebuffer")
                frameBuffer->Bind();
            }
            if (renderGroup.viewport)
            {
                SetViewport(*renderGroup.viewport);
            }

            for (const auto& renderCmd : renderGroup.renderCommands)
            {
                renderCmd->Execute();
            }

            if (frameBuffer)
            {
                SPARK_PROFILE_BEGIN_BLOCK("Unbind Framebuffer")
                frameBuffer->UnBind();
            }
            SPARK_PROFILE_END_BLOCK
            EndDebugEvent();
        }

        SPARK_PROFILE_BEGIN_BLOCK("Commit framebuffers")
        for (const auto& frameBuffer : frameBuffers)
        {
            frameBuffer->Commit();
        }
        SPARK_PROFILE_END_BLOCK
    }

    void Renderer::Submit(size_t group, commands::RenderCommand *renderCommand)
    {
        m_RenderCommandMutex.lock();
        m_RenderGroups[group].renderCommands.push_back(renderCommand);
        m_RenderCommandMutex.unlock();
    }

    size_t Renderer::AllocRenderGroup(RenderStage stage, int layer)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        auto& renderGroup = m_RenderGroups.emplace_back();
        renderGroup.layer = layer;
        renderGroup.stage = stage;
        return m_RenderGroups.size() - 1;
    }

    void Renderer::SetFrameBuffer(size_t group, const FrameBufferHandle& fb)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        m_RenderGroups[group].frameBuffer = fb;
    }

    void Renderer::SetRenderGroupViewport(size_t group, const RenderViewport& viewport)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        m_RenderGroups[group].viewport = viewport;
    }

    FrameBufferHandle Renderer::GetFrameBuffer(size_t group)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        return m_RenderGroups[group].frameBuffer;
    }
}
