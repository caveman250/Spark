#pragma once

#include "LightSetup.h"
#include "engine/memory/Arena.h"
#include "RenderCommand.h"
#include "RenderState.h"
#include "spark.h"
#include "RenderGroup.h"

namespace se::camera
{
    struct ActiveCameraComponent;
}

namespace se::render
{
    struct DirLight;
    template<typename T>
    concept ARenderCommand = std::is_base_of<commands::RenderCommand, T>::value;

    class FrameBuffer;
    class Material;

    SPARK_ENUM()
    enum class RenderAPI
    {
        OpenGL,
        Metal
    };

    class Renderer
    {
    public:
        static Renderer* Create();
        static void Shutdown();
        template <typename T>
        static T* Get();
        virtual RenderAPI GetRenderAPIType() const = 0;

        virtual ~Renderer() {}
        virtual void Init() = 0;

        template <ARenderCommand T, typename... Args>
        T* AllocRenderCommand(Args&&... args);

        template <ARenderCommand T, typename... Args>
        void Submit(size_t group, Args&&... args);

        template <ARenderCommand T, typename... Args>
        void Submit(Args&&... args);

        void Submit(size_t group, commands::RenderCommand* renderCommand);
        const RenderState& GetCachedRenderState() const { return m_CachedRenderState; }
        const Material* GetBoundMaterial() const { return m_RenderGroups[m_ActiveRenderGroup].boundMaterial; }
        void SetBoundMaterial(Material* material) { m_RenderGroups[m_ActiveRenderGroup].boundMaterial = material; }
        void SetLastRenderState(const RenderState& rs);

        const LightSetup& GetLightSetup() const { return m_LightSetup; }
        void AddPointLight(const PointLight& light);
        void AddDirLight(const DirLight& light);
        const std::shared_ptr<asset::Texture>& GetEmptyPointShadowMap();

        virtual void BeginDebugEvent(const char* name) = 0;
        virtual void EndDebugEvent() = 0;
        virtual void SetViewport(const RenderViewport& viewport) = 0;

        size_t AllocRenderGroup(RenderStage stage, int layer);
        size_t GetDefaultRenderGroup() { return m_DefaultRenderGroup; }

        virtual void SetFrameBuffer(size_t group, const std::shared_ptr<FrameBuffer>& fb);
        void SetRenderGroupViewport(size_t group, const RenderViewport& viewport);
        const std::shared_ptr<FrameBuffer>& GetFrameBuffer(size_t group);

        virtual bool SupportsMultiThreadedRendering() const = 0;

        void Update();

        virtual void PrepareFrame() {}
        virtual void Render();
        virtual void EndFrame();

        void PushScissor(const ui::Rect& rect);
        std::optional<ui::Rect> PeekScissor() const;
        std::optional<ui::Rect> PopScissor();
    protected:

        void SortDrawCommands();
        void ExecuteDrawCommands();

        std::vector<RenderGroup> m_RenderGroups = {};

        memory::Arena m_RenderCommandsArena = memory::Arena(20000000);

        RenderState m_CachedRenderState = {};
        LightSetup m_LightSetup = {};
        std::shared_ptr<asset::Texture> m_EmptyPointShadowMap;
        size_t m_DefaultRenderGroup = 0;
        size_t m_ActiveRenderGroup = 0;

        std::mutex m_RenderGroupMutex = {};
        std::mutex m_RenderCommandMutex = {};
        std::mutex m_LightsMutex = {};

        std::vector<ui::Rect> m_ScissorStack = {};

        static Renderer* s_Renderer;
    };

    template<ARenderCommand T, typename... Args>
    T* Renderer::AllocRenderCommand(Args &&... args)
    {
        m_RenderCommandMutex.lock();
        T* ret = m_RenderCommandsArena.Alloc<T>(std::forward<Args>(args)...);
        m_RenderCommandMutex.unlock();
        return ret;
    }

    template<ARenderCommand T, typename... Args>
    void Renderer::Submit(size_t group, Args&&... args)
    {
        Submit(group, AllocRenderCommand<T>(std::forward<Args>(args)...));
    }

    template<ARenderCommand T, typename... Args>
    void Renderer::Submit(Args &&... args)
    {
        Submit(GetDefaultRenderGroup(), AllocRenderCommand<T>(std::forward<Args>(args)...));
    }

    template <typename T>
    T* Renderer::Get()
    {
        return static_cast<T*>(s_Renderer);
    }
}
