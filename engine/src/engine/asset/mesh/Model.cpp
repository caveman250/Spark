#include "spark.h"
#include "Model.h"
#include "ofbx.h"
#include "engine/asset/meta/ModelMetaData.h"

namespace se::asset
{
    math::Vec3 ConvertPosition(const int upAxis, const ofbx::Vec3& v, const std::shared_ptr<meta::ModelMetaData>& meta)
    {
        switch (upAxis)
        {
            case 0:
                SPARK_ASSERT(false); // need to test this with a real asset.
                return {
                    v.x * meta->importScale,
                    v.y * meta->importScale,
                    v.z * meta->importScale
                };
            case 1:
                return {
                    v.x * meta->importScale,
                    v.y * meta->importScale,
                    v.z * meta->importScale
                };
            case 2:
            {
                return {
                    v.x * meta->importScale,
                    v.z * meta->importScale,
                   -v.y * meta->importScale
                };
            }
            default:
                SPARK_ASSERT(false);
                return {
                    v.x * meta->importScale,
                    v.y * meta->importScale,
                    v.z * meta->importScale
                };
        }
    }

    math::Vec3 ConvertNormal(const int upAxis, const ofbx::Vec3& v)
    {
        switch (upAxis)
        {
            case 0:
                SPARK_ASSERT(false); // need to test this with a real asset.
                return  { v.x, v.y, v.z };
            case 1:
                return  { v.x, v.y, v.z };
            case 2:
            {
                return {
                    v.x,
                    v.z,
                   -v.y
                };
            }
            default:
                SPARK_ASSERT(false);
                return  { v.x, v.y, v.z };
        }
    }

    Model::Model(const Model& other)
    {
        m_Mesh = other.m_Mesh;
        m_Material = other.m_Material;
    }

    std::shared_ptr<meta::MetaData> Model::CreateMetaData() const
    {
        return std::make_shared<meta::ModelMetaData>(m_Path);
    }

    std::shared_ptr<Model> Model::FromFBX(const ofbx::IScene* fbxScene, const std::shared_ptr<meta::ModelMetaData>& meta)
    {
        auto ret = std::make_shared<Model>();
        StaticMesh& staticMesh = ret->m_Mesh;

        const ofbx::GlobalSettings* settings = fbxScene->getGlobalSettings();
        const int upAxis = settings->UpAxis;        // 0=X, 1=Y, 2=Z
        // int upSign = settings->UpAxisSign;    // TODO usually +1
        // double unitScale = settings->UnitScaleFactor; TODO

        // i want 1, 1, 1

        const int mesh_count = fbxScene->getMeshCount();
        math::Vec3 boundsMin = math::Vec3::Max();
        math::Vec3 boundsMax(std::numeric_limits<float>::lowest());

        // output unindexed geometry
        for (int mesh_idx = 0; mesh_idx < mesh_count; ++mesh_idx)
        {
            const ofbx::Mesh& mesh = *fbxScene->getMesh(mesh_idx);
            const ofbx::GeometryData& geom = mesh.getGeometryData();

            const ofbx::Vec3Attributes positions = geom.getPositions();
            const ofbx::Vec3Attributes normals = geom.getNormals();
            const ofbx::Vec2Attributes uvs = geom.getUVs();

            for (int partition_idx = 0; partition_idx < geom.getPartitionCount(); ++partition_idx)
            {
                //SPARK_ASSERT(partition_idx == 0); // TODO multiple meshes

                const ofbx::GeometryPartition& partition = geom.getPartition(partition_idx);

                for (int polygon_idx = 0; polygon_idx < partition.polygon_count; ++polygon_idx)
                {
                    const ofbx::GeometryPartition::Polygon& poly = partition.polygons[polygon_idx];

                    for (int i = 1; i + 1 < poly.vertex_count; ++i)
                    {
                        const int idx[3] = {
                            poly.from_vertex,
                            poly.from_vertex + i,
                            poly.from_vertex + i + 1
                        };

                        for (int v = 0; v < 3; ++v)
                        {
                            const int pv = idx[v];

                            //ofbx::DVec3 tp = transform * ofbx::DVec3(p.x, p.y, p.z);
                            math::Vec3 pos = ConvertPosition(upAxis, positions.get(pv), meta);
                            staticMesh.vertices.emplace_back(pos);

                            boundsMin = math::Min(boundsMin, pos);
                            boundsMax = math::Max(boundsMax, pos);

                            if (normals.values)
                            {
                                staticMesh.normals.emplace_back(ConvertNormal(upAxis, normals.get(pv)));
                            }

                            if (uvs.values)
                            {
                                int uv_index = pv;

                                if (uvs.indices)
                                    uv_index = uvs.indices[pv];

                                ofbx::Vec2 uv = uvs.values[uv_index];
                                staticMesh.uvs.emplace_back(meta->flipUVX ? 1.f - uv.x : uv.x,
                                    meta->flipUVY ? 1.f - uv.y : uv.y);
                            }

                            staticMesh.indices.push_back(
                                static_cast<uint32_t>(staticMesh.vertices.size() - 1));
                        }
                    }
                }

            }
        }

        if (!staticMesh.vertices.empty())
        {
            staticMesh.obb.center = (boundsMin + boundsMax) / 2.f;
            staticMesh.obb.extents = (boundsMax - boundsMin) / 2.f;
        }

        return ret;
    }

    const std::shared_ptr<render::VertexBuffer>& Model::GetVertexBuffer()
    {
        auto guard = std::lock_guard(m_BufferMutex);
        return m_VertexBuffer;
    }

    const std::shared_ptr<render::IndexBuffer>& Model::GetIndexBuffer()
    {
        auto guard = std::lock_guard(m_BufferMutex);
        return m_IndexBuffer;
    }

    void Model::SetVertexBuffer(const std::shared_ptr<render::VertexBuffer>& buffer)
    {
        m_VertexBuffer = buffer;
    }

    void Model::SetIndexBuffer(const std::shared_ptr<render::IndexBuffer>& buffer)
    {
        m_IndexBuffer = buffer;
    }

    void Model::LockBufferMutex(bool locked)
    {
        if (locked)
            m_BufferMutex.lock();
        else
            m_BufferMutex.unlock();
    }
}
