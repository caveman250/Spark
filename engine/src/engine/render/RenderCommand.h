#pragma once
#include "IndexRange.h"
#include "spark.h"
#include "ResourceHandle.h"
#include "engine/ui/Rect.h"

namespace se::render
{
    struct RenderState;
}

namespace se::render
{
    class MaterialInstance;
    class MaterialState;
    class Renderer;
    class UniformState;
}

namespace se
{
    class IWindow;
}

namespace se::render::commands
{
    SPARK_ENUM()
    enum class RenderStage
    {
        Clear,
        Scene,
        UI
    };

    class RenderCommand
    {
    public:
        virtual ~RenderCommand() {}
        virtual void Execute() = 0;
        virtual RenderStage GetRenderStage() const = 0;
        virtual const RenderState& GetRenderState() const = 0;
        virtual math::Vec3 GetPos() const { return {}; }
        virtual void Prepare(const Renderer&) {}
    };

    class Clear : public RenderCommand
    {
    public:
        Clear(bool clearColour, bool clearDepth, const math::Vec4& colour);
        void Execute() override;

        RenderStage GetRenderStage() const override { return RenderStage::Clear; }
        const RenderState& GetRenderState() const override;

    private:
        bool m_ClearColour = {};
        bool m_ClearDepth = {};
        math::Vec4 m_Colour = {};
    };

    class SubmitGeo : public RenderCommand
    {
    public:
        SubmitGeo(const std::shared_ptr<MaterialInstance>& materialInstance, const VertexBufferHandle& vertBuffer, const IndexBufferHandle& indexBuffer, const math::Vec3& pos, const IndexRange& range = {});
        void Execute() override;
        RenderStage GetRenderStage() const override { return RenderStage::Scene; }
        const RenderState& GetRenderState() const override;
        math::Vec3 GetPos() const override;
        void Prepare(const Renderer& renderer) override;

    private:
        MaterialStateHandle m_Material = {};
        UniformsHandle m_Uniforms = {};
        MaterialState* m_MaterialState = nullptr;
        UniformState* m_UniformState = nullptr;
        VertexBufferHandle m_VertBuffer = {};
        IndexBufferHandle m_IndexBuffer = {};
        math::Vec3 m_Pos = {};
        IndexRange m_Range = {};
    };

    class SubmitUI : public RenderCommand
    {
    public:
        SubmitUI(const std::shared_ptr<MaterialInstance>& materialInstance, const VertexBufferHandle& vertBuffer, const IndexBufferHandle& indexBuffer);
        void Execute() override;
        RenderStage GetRenderStage() const override { return RenderStage::UI; }
        const RenderState& GetRenderState() const override;
        void Prepare(const Renderer& renderer) override;

    private:
        MaterialStateHandle m_Material = {};
        UniformsHandle m_Uniforms = {};
        MaterialState* m_MaterialState = nullptr;
        UniformState* m_UniformState = nullptr;
        VertexBufferHandle m_VertBuffer = {};
        IndexBufferHandle m_IndexBuffer = {};

    };

    class PushScissor : public RenderCommand
    {
    public:
        PushScissor(const ui::Rect& rect);
        void Execute() override;
        RenderStage GetRenderStage() const override { return RenderStage::UI; }
        const RenderState& GetRenderState() const override;
    private:
        ui::Rect m_Rect;
    };

    class PopScissor : public RenderCommand
    {
    public:
        PopScissor();
        void Execute() override;
        RenderStage GetRenderStage() const override { return RenderStage::UI; }
        const RenderState& GetRenderState() const override;
    };
}
