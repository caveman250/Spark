#pragma once

#include "spark.h"
#include "engine/debug/Graphics.h"

namespace se::asset
{
    struct StaticMesh;
}

namespace se::math
{
    struct Vec3;
}

namespace se::render
{
    enum class VertexStreamType
    {
        Position,
        Colour,
        UV,
        Normal,
        Tangent,
        Bitangent,
        BoneIndices,
        BoneWeights
    };
    struct VertexStream
    {
        VertexStreamType type;
        uint8_t stride;
        std::variant<std::vector<float>, std::vector<int32_t>> data;

        bool IsInteger() const { return std::holds_alternative<std::vector<int32_t>>(data); }
        size_t GetElementCount() const { return std::visit([](const auto& values) { return values.size(); }, data); }
        const void* GetData() const { return std::visit([](const auto& values) -> const void* { return values.data(); }, data); }
    };

    class VertexBuffer
    {
    public:
        static std::shared_ptr<VertexBuffer> CreateVertexBuffer(const asset::StaticMesh& mesh);
        static std::shared_ptr<VertexBuffer> CreateVertexBuffer(const std::vector<debug::Line>& lines);

        size_t GetVertexCount() const;

        VertexBuffer(const asset::StaticMesh& mesh);
        VertexBuffer(const std::vector<debug::Line>& lines);
        virtual ~VertexBuffer() = default;
        virtual void CreatePlatformResource() = 0;
        virtual void Bind() = 0;
        virtual void Unbind() = 0;

        const std::map<VertexStreamType, VertexStream>& GetVertexStreams() const { return m_VertexStreams; }

    protected:
        void GenerateVertexStreams(const asset::StaticMesh& mesh);

        std::map<VertexStreamType, VertexStream> m_VertexStreams;
    };
}
