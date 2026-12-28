#pragma once

#include "LightSetup.h"
#include "MaterialState.h"
#include "UniformStorage.h"
#include "engine/memory/Arena.h"
#include "RenderCommand.h"
#include "RenderState.h"
#include "RenderResourceRegistry.h"
#include "ResourceHandle.h"
#include "VertexBuffer.h"
#include "engine/asset/texture/Format.h"
#include "spark.h"
#include "RenderGroup.h"
#include "SharedLightUniforms.h"

#include <array>
#include <atomic>
#include <functional>

namespace se::camera
{
    struct ActiveCameraComponent;
}

namespace se::render
{
    struct DirLight;
    struct SpotLight;
    struct RectLight;
    template<typename T>
    concept ARenderCommand = std::is_base_of<commands::RenderCommand, T>::value;

    class FrameBuffer;
    class IndexBuffer;
    class UniformState;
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

    struct FrameBufferReadback
    {
        math::IntVec2 size = {};
        std::vector<uint8_t> pixels = {};
        std::atomic<bool> complete = false;
    };

    SPARK_ENUM()
    enum class RenderAPI
    {
        OpenGL,
        Metal,
        Vulkan
    };

    namespace vulkan
    {
        class FrameBuffer;
        class MaterialInstancePlatformResources;
    }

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
        const MaterialState* GetBoundMaterial() const { return m_Frames[m_RenderFrame].renderGroups[m_ActiveRenderGroup].boundMaterial; }
        void SetBoundMaterial(MaterialState* material) { m_Frames[m_RenderFrame].renderGroups[m_ActiveRenderGroup].boundMaterial = material; }
        void SetLastRenderState(const RenderState& rs);
        void BindSharedUniforms(const MaterialState& material, const VertexBuffer& vb);

        const LightSetup& GetLightSetup() const { return m_Frames[m_RecordFrame].lightSetup; }
        const LightSetup& GetRenderLightSetup() const;
        void SetRenderGroupLights(size_t group, const LightSetup& lights);
        std::shared_ptr<FrameBufferReadback> ReadFrameBuffer(const FrameBufferHandle& frameBuffer);
        const math::IntVec2& GetRenderWindowSize() const { return m_Frames[m_RenderFrame].windowSize; }
        size_t GetRenderFrameIndex() const { return m_RenderFrame; }
        void AddPointLight(const PointLight& light);
        void AddDirLight(const DirLight& light);
        void AddSpotLight(const SpotLight& light);
        void AddRectLight(const RectLight& light);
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

        MaterialStateHandle CreateMaterialState(const MaterialDesc& desc);
        UniformsHandle CreateUniforms(const UniformStorage& uniforms);

        void UpdateMaterialState(const MaterialStateHandle& material, MaterialDesc desc);
#if SPARK_EDITOR
        // Blocks until the renderer is idle.
        std::string ValidateMaterial(const MaterialDesc& desc, const VertexBufferHandle& vertexBuffer);
#endif
        void SetMaterialRenderState(const MaterialStateHandle& material, const RenderState& renderState);
        void SetUniforms(const UniformsHandle& uniforms, const UniformStorage& values);
        template <typename T>
        void SetUniform(const UniformsHandle& uniforms, const std::string& name, int count, const T* value, bool internal = false);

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

        // The render thread must be idle.
        void BeginRender();
        void WaitForIdle() const { m_Rendering.wait(true); }

        virtual void PrepareFrame() {}
        virtual void Render();
        virtual void EndFrame();

        void PushScissor(const ui::Rect& rect);
        std::optional<ui::Rect> PeekScissor() const;
        std::optional<ui::Rect> PopScissor();
    protected:
        static constexpr size_t FrameCount = 2;

        struct FrameData
        {
            std::vector<RenderGroup> renderGroups = {};
            memory::Arena commandsArena = memory::Arena(20000000);
            LightSetup lightSetup = {};
            std::vector<LightSetup> groupLights = {};
            std::vector<std::pair<FrameBufferHandle, std::shared_ptr<FrameBufferReadback>>> readbacks = {};
            math::Vec3 cameraPos = {};
            math::IntVec2 windowSize = {};
        };

        virtual void ResetRenderState() { m_CachedRenderState = {}; }
        void SortDrawCommands();
        void ExecuteDrawCommands();

        std::shared_ptr<MaterialState> Resolve(const MaterialStateHandle& handle) const;
        std::shared_ptr<UniformState> Resolve(const UniformsHandle& handle) const;
        std::shared_ptr<TextureResource> Resolve(const TextureResourceHandle& handle) const;
        std::shared_ptr<VertexBuffer> Resolve(const VertexBufferHandle& handle) const;
        std::shared_ptr<IndexBuffer> Resolve(const IndexBufferHandle& handle) const;
        std::shared_ptr<FrameBuffer> Resolve(const FrameBufferHandle& handle) const;

        RenderResourceRegistry m_Resources = {};

        std::array<FrameData, FrameCount> m_Frames = {};
        size_t m_RecordFrame = 0;
        size_t m_RenderFrame = 1;
        std::atomic<bool> m_Rendering = false;

        RenderState m_CachedRenderState = {};
        SharedLightUniforms m_SharedLightUniforms = {};
        std::vector<std::unique_ptr<SharedLightUniforms>> m_GroupLightUniforms = {};
        std::shared_ptr<asset::Texture> m_EmptyPointShadowMap;
        size_t m_DefaultRenderGroup = 0;
        size_t m_ActiveRenderGroup = 0;
        FrameBuffer* m_ActiveFrameBuffer = nullptr;

        std::mutex m_RenderGroupMutex = {};
        std::mutex m_RenderCommandMutex = {};
        std::mutex m_LightsMutex = {};

        std::vector<ui::Rect> m_ScissorStack = {};

        static Renderer* s_Renderer;

    private:
        void QueueUpdate(std::function<void()> update);
        void SetUniformValues(const UniformsHandle& uniforms, const std::function<void(UniformStorage&)>& set) const;
        void ApplyUpdates();

        std::mutex m_UpdatesMutex = {};
        std::vector<std::function<void()>> m_Updates = {};

        friend class RenderResourceRegistry;
        friend class commands::SubmitGeo;
        friend class commands::SubmitUI;
        friend class metal::FrameBuffer;
        friend class metal::MaterialInstancePlatformResources;
        friend class opengl::FrameBuffer;
        friend class opengl::MaterialInstancePlatformResources;
        friend class vulkan::FrameBuffer;
        friend class vulkan::MaterialInstancePlatformResources;
    };

    template <typename T>
    void Renderer::SetUniform(const UniformsHandle& uniforms, const std::string& name, const int count, const T* value, const bool internal)
    {
        if constexpr (std::is_same_v<T, asset::AssetReference<asset::Texture>>)
        {
            std::vector<std::shared_ptr<asset::Texture>> textures;
            for (int i = 0; i < count; ++i)
            {
                textures.push_back(value[i].IsSet() ? value[i].GetAsset() : nullptr);
            }
            SetUniform(uniforms, name, count, textures.data(), internal);
        }
        else
        {
            QueueUpdate([this, uniforms, name, values = std::vector<T>(value, value + count), internal]
            {
                SetUniformValues(uniforms, [&](UniformStorage& storage)
                {
                    storage.SetValue(name, static_cast<int>(values.size()), values.data(), internal);
                });
            });
        }
    }

    template<ARenderCommand T, typename... Args>
    T* Renderer::AllocRenderCommand(Args &&... args)
    {
        m_RenderCommandMutex.lock();
        T* ret = m_Frames[m_RecordFrame].commandsArena.Alloc<T>(std::forward<Args>(args)...);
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
