#include "VertexBuffer.h"

#include "engine/asset/mesh/SkinnedMesh.h"
#include "engine/asset/mesh/StaticMesh.h"

namespace se::render
{
    size_t VertexBuffer::GetVertexCount() const
    {
        if (m_VertexStreams.empty())
        {
            return 0;
        }

        auto& firstStream = m_VertexStreams.begin()->second;
        return firstStream.GetElementCount() / firstStream.stride;

    }

    VertexBuffer::VertexBuffer(const asset::StaticMesh& mesh)
    {
        GenerateVertexStreams(mesh);
    }

    VertexBuffer::VertexBuffer(const std::vector<debug::Line>& lines)
    {
        if (!lines.empty())
        {
            VertexStream& pos = m_VertexStreams[VertexStreamType::Position];
            pos.type = VertexStreamType::Position;
            pos.stride = 3;
            auto& posData = pos.data.emplace<std::vector<float>>();
            posData.reserve(lines.size() * 3 * 2);
            VertexStream& colour = m_VertexStreams[VertexStreamType::Colour];
            colour.type = VertexStreamType::Colour;
            colour.stride = 4;
            auto& colourData = colour.data.emplace<std::vector<float>>();
            colourData.reserve(lines.size() * 4 * 2);
            for (const auto& line : lines)
            {
                posData.push_back(line.start.x);
                posData.push_back(line.start.y);
                posData.push_back(line.start.z);
                colourData.push_back(line.colour.x);
                colourData.push_back(line.colour.y);
                colourData.push_back(line.colour.z);
                colourData.push_back(line.colour.w);

                posData.push_back(line.end.x);
                posData.push_back(line.end.y);
                posData.push_back(line.end.z);
                colourData.push_back(line.colour.x);
                colourData.push_back(line.colour.y);
                colourData.push_back(line.colour.z);
                colourData.push_back(line.colour.w);
            }
        }
    }

    void VertexBuffer::GenerateVertexStreams(const asset::StaticMesh& mesh)
    {
        if (!mesh.vertices.empty())
        {
            VertexStream& stream = m_VertexStreams[VertexStreamType::Position];
            stream.type = VertexStreamType::Position;
            stream.stride = 3;
            auto& data = stream.data.emplace<std::vector<float>>();
            data.reserve(mesh.vertices.size() * 3);
            for (const auto& vec : mesh.vertices)
            {
                data.push_back(vec.x);
                data.push_back(vec.y);
                data.push_back(vec.z);
            }
        }

        if (!mesh.normals.empty())
        {
            VertexStream& stream = m_VertexStreams[VertexStreamType::Normal];
            stream.type = VertexStreamType::Normal;
            stream.stride = 3;
            auto& data = stream.data.emplace<std::vector<float>>();
            data.reserve(mesh.normals.size() * 3);
            for (const auto& vec : mesh.normals)
            {
                data.push_back(vec.x);
                data.push_back(vec.y);
                data.push_back(vec.z);
            }
        }

        if (!mesh.uvs.empty())
        {
            VertexStream& stream = m_VertexStreams[VertexStreamType::UV];
            stream.type = VertexStreamType::UV;
            stream.stride = 2;
            auto& data = stream.data.emplace<std::vector<float>>();
            data.reserve(mesh.uvs.size() * 3);
            for (const auto& vec : mesh.uvs)
            {
                data.push_back(vec.x);
                data.push_back(vec.y);
            }
        }

        if (!mesh.colours.empty())
        {
            VertexStream& stream = m_VertexStreams[VertexStreamType::Colour];
            stream.type = VertexStreamType::Colour;
            stream.stride = 4;
            auto& data = stream.data.emplace<std::vector<float>>();
            data.reserve(mesh.colours.size() * 4);
            for (const auto& vec : mesh.colours)
            {
                data.insert(data.end(), { vec.x, vec.y, vec.z, vec.w });
            }
        }

        const auto* skinnedMesh = dynamic_cast<const asset::SkinnedMesh*>(&mesh);
        if (skinnedMesh && !skinnedMesh->boneIndices.empty())
        {
            VertexStream& indexStream = m_VertexStreams[VertexStreamType::BoneIndices];
            indexStream.type = VertexStreamType::BoneIndices;
            indexStream.stride = 4;
            auto& indices = indexStream.data.emplace<std::vector<int32_t>>();
            indices.reserve(skinnedMesh->boneIndices.size() * 4);
            for (const auto& vec : skinnedMesh->boneIndices)
            {
                indices.insert(indices.end(), { vec.x, vec.y, vec.z, vec.w });
            }

            VertexStream& weightStream = m_VertexStreams[VertexStreamType::BoneWeights];
            weightStream.type = VertexStreamType::BoneWeights;
            weightStream.stride = 4;
            auto& weights = weightStream.data.emplace<std::vector<float>>();
            weights.reserve(skinnedMesh->boneWeights.size() * 4);
            for (const auto& vec : skinnedMesh->boneWeights)
            {
                weights.insert(weights.end(), { vec.x, vec.y, vec.z, vec.w });
            }
        }
    }
}
