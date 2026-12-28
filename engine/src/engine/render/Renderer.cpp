#include "Renderer.h"

#include "FrameBuffer.h"
#include "engine/Application.h"
#include "engine/profiling/Profiler.h"

#include "engine/camera/ActiveCameraComponent.h"
#include "opengl/OpenGLRenderer.h"
#include "metal/MetalRenderer.h"
#include "vulkan/VulkanRenderer.h"
#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "platform/IWindow.h"

namespace se::render
{
    Renderer *Renderer::s_Renderer = nullptr;

    Renderer *Renderer::Create()
    {
#if VULKAN_RENDERER
        s_Renderer = new vulkan::VulkanRenderer();
#elif OPENGL_RENDERER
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

    void Renderer::BindSharedUniforms(const MaterialState& material, const VertexBuffer& vb)
    {
        auto& group = m_Frames[m_RenderFrame].renderGroups[m_ActiveRenderGroup];
        auto& lightUniforms = group.lightSetupIndex < 0 ? m_SharedLightUniforms : *m_GroupLightUniforms[group.lightSetupIndex];
        group.boundSharedUniforms = lightUniforms.Bind(material, vb, group.boundSharedUniforms);
    }

    const LightSetup& Renderer::GetRenderLightSetup() const
    {
        const auto& frame = m_Frames[m_RenderFrame];
        const int index = frame.renderGroups[m_ActiveRenderGroup].lightSetupIndex;
        return index < 0 ? frame.lightSetup : frame.groupLights[index];
    }

    void Renderer::SetRenderGroupLights(const size_t group, const LightSetup& lights)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        auto& frame = m_Frames[m_RecordFrame];
        frame.renderGroups[group].lightSetupIndex = static_cast<int>(frame.groupLights.size());
        frame.groupLights.push_back(lights);
    }

    std::shared_ptr<FrameBufferReadback> Renderer::ReadFrameBuffer(const FrameBufferHandle& frameBuffer)
    {
        auto readback = std::make_shared<FrameBufferReadback>();
        readback->size = GetFrameBufferSize(frameBuffer);
        auto guard = std::lock_guard(m_RenderGroupMutex);
        m_Frames[m_RecordFrame].readbacks.emplace_back(frameBuffer, readback);
        return readback;
    }

    void Renderer::AddPointLight(const PointLight &light)
    {
        m_LightsMutex.lock();
        m_Frames[m_RecordFrame].lightSetup.pointLights.push_back(light);
        m_LightsMutex.unlock();
    }

    const std::shared_ptr<asset::Texture>& Renderer::GetEmptyPointShadowMap()
    {
        if (!m_EmptyPointShadowMap)
        {
            m_EmptyPointShadowMap = asset::Texture::CreateCube(1, asset::texture::Format::Depth32, asset::texture::Usage::Read);
        }
        return m_EmptyPointShadowMap;
    }

    void Renderer::AddDirLight(const DirLight& light)
    {
        m_LightsMutex.lock();
        m_Frames[m_RecordFrame].lightSetup.dirLights.push_back(light);
        m_LightsMutex.unlock();
    }

    void Renderer::AddSpotLight(const SpotLight& light)
    {
        m_LightsMutex.lock();
        m_Frames[m_RecordFrame].lightSetup.spotLights.push_back(light);
        m_LightsMutex.unlock();
    }

    void Renderer::AddRectLight(const RectLight& light)
    {
        m_LightsMutex.lock();
        m_Frames[m_RecordFrame].lightSetup.rectLights.push_back(light);
        m_LightsMutex.unlock();
    }

    void Renderer::Update()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Renderer::Update");
        m_Frames[m_RecordFrame].lightSetup.Reset();
        m_DefaultRenderGroup = AllocRenderGroup(render::RenderStage::Main3D, 0);
        Submit<commands::Clear>(true, true, math::Vec4(0.1f, 0.1f, 0.1f, 1.f));
    }

    void Renderer::BeginRender()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Renderer::BeginRender");
        auto& frame = m_Frames[m_RecordFrame];

        ApplyUpdates();

        auto* app = Application::Get();
        frame.cameraPos = app->GetWorld()->GetSingletonComponent<camera::ActiveCameraComponent>()->pos;
        frame.windowSize = math::IntVec2(app->GetWindow()->GetWidth(), app->GetWindow()->GetHeight());

        m_RenderFrame = m_RecordFrame;
        m_RecordFrame = (m_RecordFrame + 1) % FrameCount;
        m_Rendering = true;
    }

    void Renderer::Render()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Renderer::Render");
        for (const auto& group : m_Frames[m_RenderFrame].renderGroups)
        {
            for (auto* renderCommand : group.renderCommands)
            {
                renderCommand->Prepare(*this);
            }
        }
        m_SharedLightUniforms.Update(m_Frames[m_RenderFrame].lightSetup);
        const auto& groupLights = m_Frames[m_RenderFrame].groupLights;
        for (size_t i = 0; i < groupLights.size(); ++i)
        {
            if (i == m_GroupLightUniforms.size())
            {
                m_GroupLightUniforms.push_back(std::make_unique<SharedLightUniforms>());
            }
            m_GroupLightUniforms[i]->Update(groupLights[i]);
        }
        SortDrawCommands();
        ExecuteDrawCommands();
    }

    void Renderer::EndFrame()
    {
        auto& frame = m_Frames[m_RenderFrame];
        frame.renderGroups.clear();
        frame.groupLights.clear();
        for (const auto& readback : frame.readbacks | std::views::values)
        {
            readback->complete = true;
        }
        frame.readbacks.clear();
        frame.commandsArena.Reset();
        m_Resources.CollectGarbage();

        m_Rendering = false;
        m_Rendering.notify_all();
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
        auto& frame = m_Frames[m_RenderFrame];
        for (auto &group: frame.renderGroups)
        {
            std::ranges::stable_sort(group.renderCommands,[&frame](const auto &lhs, const auto &rhs)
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
                    return math::MagnitudeSquared(lhs->GetPos() - frame.cameraPos) > math::MagnitudeSquared(rhs->GetPos() - frame.cameraPos);
                }

                return lhs->GetRenderState() < rhs->GetRenderState();
            });
        }
    }

    void Renderer::ExecuteDrawCommands()
    {
        SPARK_PROFILE_FUNCTION();
        std::vector<std::shared_ptr<FrameBuffer>> frameBuffers = {};
        auto& renderGroups = m_Frames[m_RenderFrame].renderGroups;

        SPARK_PROFILE_BEGIN_BLOCK("Sort Draw Calls")
        std::ranges::sort(renderGroups, [](const RenderGroup& lhs, const RenderGroup& rhs)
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
        for (int i = static_cast<int>(renderGroups.size()) - 1; i >= 0; --i)
        {
            const auto frameBuffer = Resolve(renderGroups[i].frameBuffer);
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

        for (int i = static_cast<int>(renderGroups.size()) - 1; i >= 0; --i)
        {
            SPARK_PROFILE_BEGIN_BLOCK("Render Group")
            auto& renderGroup = renderGroups[i];
            m_ActiveRenderGroup = i;
            ResetRenderState();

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
            const auto frameBuffer = Resolve(renderGroup.frameBuffer);
            m_ActiveFrameBuffer = frameBuffer.get();
            BeginDebugEvent(groupName);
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
            m_ActiveFrameBuffer = nullptr;
        }

        SPARK_PROFILE_BEGIN_BLOCK("Commit framebuffers")
        for (const auto& frameBuffer : frameBuffers)
        {
            frameBuffer->Commit();
        }
        SPARK_PROFILE_END_BLOCK

        for (const auto& [handle, readback] : m_Frames[m_RenderFrame].readbacks)
        {
            if (const auto frameBuffer = Resolve(handle))
            {
                frameBuffer->ReadPixels(readback->pixels);
            }
        }
    }

    void Renderer::Submit(size_t group, commands::RenderCommand *renderCommand)
    {
        m_RenderCommandMutex.lock();
        m_Frames[m_RecordFrame].renderGroups[group].renderCommands.push_back(renderCommand);
        m_RenderCommandMutex.unlock();
    }

    size_t Renderer::AllocRenderGroup(RenderStage stage, int layer)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        auto& renderGroups = m_Frames[m_RecordFrame].renderGroups;
        auto& renderGroup = renderGroups.emplace_back();
        renderGroup.layer = layer;
        renderGroup.stage = stage;
        return renderGroups.size() - 1;
    }

    void Renderer::SetFrameBuffer(size_t group, const FrameBufferHandle& fb)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        m_Frames[m_RecordFrame].renderGroups[group].frameBuffer = fb;
    }

    void Renderer::SetRenderGroupViewport(size_t group, const RenderViewport& viewport)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        m_Frames[m_RecordFrame].renderGroups[group].viewport = viewport;
    }

    FrameBufferHandle Renderer::GetFrameBuffer(size_t group)
    {
        auto guard = std::lock_guard(m_RenderGroupMutex);
        return m_Frames[m_RecordFrame].renderGroups[group].frameBuffer;
    }
}
