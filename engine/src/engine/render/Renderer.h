#pragma once

#include "LightSetup.h"
#include "engine/memory/Arena.h"
#include "RenderCommand.h"
#include "RenderState.h"
#include "RenderResourceRegistry.h"
#include "ResourceHandle.h"
#include "VertexBuffer.h"
#include "engine/asset/texture/Format.h"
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
    class IndexBuffer;
    class Material;
    class MaterialInstance;
    class MaterialInstancePlatformResources;
    class MaterialPlatformResources;
    class TextureResource;

    namespace commands
    {
        class SubmitGeo;
        class SubmitUI;
    }

    namespace metal
    {
        class FrameBuffer;
        class MaterialInstancePlatformResources;
    }

    namespace opengl
    {
        class FrameBuffer;
        class MaterialInstancePlatformResources;
    }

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

        VertexBufferHandle CreateVertexBuffer(const asset::StaticMesh& mesh);
        VertexBufferHandle CreateVertexBuffer(const std::vector<debug::Line>& lines);
        IndexBufferHandle CreateIndexBuffer(const asset::StaticMesh& mesh);
        FrameBufferHandle CreateFrameBuffer(asset::texture::Format colorFormat,
                                            asset::texture::Format depthFormat,
                                            const math::IntVec2& size,
                                            const std::shared_ptr<asset::Texture>& depthTexture = nullptr,
                                            size_t depthSlice = 0);
        TextureResourceHandle CreateTextureResource(const asset::Texture& texture);

        const std::map<VertexStreamType, VertexStream>& GetVertexStreams(const VertexBufferHandle& vertexBuffer) const;
        math::IntVec2 GetFrameBufferSize(const FrameBufferHandle& frameBuffer) const;
        std::shared_ptr<asset::Texture> GetFrameBufferColorTexture(const FrameBufferHandle& frameBuffer) const;
        std::shared_ptr<asset::Texture> GetFrameBufferDepthTexture(const FrameBufferHandle& frameBuffer) const;

        virtual void BeginDebugEvent(const char* name) = 0;
        virtual void EndDebugEvent() = 0;
        virtual void SetViewport(const RenderViewport& viewport) = 0;

        size_t AllocRenderGroup(RenderStage stage, int layer);
        size_t GetDefaultRenderGroup() { return m_DefaultRenderGroup; }

        virtual void SetFrameBuffer(size_t group, const FrameBufferHandle& fb);
        void SetRenderGroupViewport(size_t group, const RenderViewport& viewport);
        FrameBufferHandle GetFrameBuffer(size_t group);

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

        std::shared_ptr<MaterialPlatformResources> Resolve(const MaterialPlatformResourcesHandle& handle) const;
        std::shared_ptr<MaterialInstancePlatformResources> Resolve(const MaterialInstancePlatformResourcesHandle& handle) const;
        std::shared_ptr<TextureResource> Resolve(const TextureResourceHandle& handle) const;
        std::shared_ptr<VertexBuffer> Resolve(const VertexBufferHandle& handle) const;
        std::shared_ptr<IndexBuffer> Resolve(const IndexBufferHandle& handle) const;
        std::shared_ptr<FrameBuffer> Resolve(const FrameBufferHandle& handle) const;

        RenderResourceRegistry m_Resources = {};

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

    private:
        MaterialPlatformResourcesHandle Register(std::shared_ptr<MaterialPlatformResources> resources);
        MaterialInstancePlatformResourcesHandle Register(std::shared_ptr<MaterialInstancePlatformResources> resources);

        friend class Material;
        friend class MaterialInstance;
        friend class UniformStorage;
        friend class RenderResourceRegistry;
        friend class commands::SubmitGeo;
        friend class commands::SubmitUI;
        friend class metal::FrameBuffer;
        friend class metal::MaterialInstancePlatformResources;
        friend class opengl::FrameBuffer;
        friend class opengl::MaterialInstancePlatformResources;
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
