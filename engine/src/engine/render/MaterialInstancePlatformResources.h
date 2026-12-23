#pragma once

#include "spark.h"
#include "engine/asset/shader/ast/Types.h"
#include "engine/render/VertexBuffer.h"
#include "engine/render/MaterialState.h"

namespace se::render
{
    enum class UniformScope
    {
        Instance,
        Shared
    };

    class MaterialInstancePlatformResources
    {
    public:
        static std::shared_ptr<MaterialInstancePlatformResources> Create(const MaterialState& material, UniformScope scope = UniformScope::Instance);
        virtual ~MaterialInstancePlatformResources() = default;
        virtual void Bind(const VertexBuffer& vb) = 0;
        virtual void CreatePlatformResources(const MaterialState& material) = 0;
        virtual void DestroyPlatformResources() = 0;
        virtual void SetUniformInternal(const std::string& name,
                                asset::shader::ast::AstType type,
                                int count,
                                const void* value,
                                const MaterialState& material) = 0;

    protected:
        UniformScope m_Scope = UniformScope::Instance;
    };
}
