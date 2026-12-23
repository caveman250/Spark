#include "spark.h"
#include "SkinnedModel.h"
#include "ofbx.h"
#include "engine/asset/meta/ModelMetaData.h"

namespace se::asset
{
    constexpr float ClipSampleRate = 30.f;
    constexpr double FbxTicksPerSecond = 46186158000.0;

    static math::Mat4 ToMat4(const ofbx::DMatrix& m)
    {
        math::Mat4 ret;
        for (int column = 0; column < 4; ++column)
        {
            ret[column] = math::Vec4(static_cast<float>(m.m[column * 4]),
                                     static_cast<float>(m.m[column * 4 + 1]),
                                     static_cast<float>(m.m[column * 4 + 2]),
                                     static_cast<float>(m.m[column * 4 + 3]));
        }
        return ret;
    }

    static math::Mat4 GetEngineBasis(const ofbx::GlobalSettings& settings, const float importScale)
    {
        const float scale = settings.UnitScaleFactor * 0.01f * importScale;
        if (settings.UpAxis == ofbx::UpVector_AxisZ)
        {
            return { scale, 0.f, 0.f, 0.f,
                     0.f, 0.f, -scale, 0.f,
                     0.f, scale, 0.f, 0.f,
                     0.f, 0.f, 0.f, 1.f };
        }

        SPARK_ASSERT(settings.UpAxis == ofbx::UpVector_AxisY);
        return { scale, 0.f, 0.f, 0.f,
                 0.f, scale, 0.f, 0.f,
                 0.f, 0.f, scale, 0.f,
                 0.f, 0.f, 0.f, 1.f };
    }

    static void AddBoneWithAncestors(const ofbx::Object* node, const ofbx::Object* root, std::vector<const ofbx::Object*>& nodes)
    {
        if (!node || node == root || std::ranges::contains(nodes, node))
        {
            return;
        }

        AddBoneWithAncestors(node->getParent(), root, nodes);
        nodes.push_back(node);
    }

    static int FindBone(const std::vector<const ofbx::Object*>& nodes, const ofbx::Object* node)
    {
        const auto it = std::ranges::find(nodes, node);
        return it != nodes.end() ? static_cast<int>(std::distance(nodes.begin(), it)) : -1;
    }

    static animation::BoneTransform ToBoneTransform(const math::Mat4& matrix)
    {
        animation::BoneTransform ret;
        math::DecomposeTransform(matrix, ret.position, ret.rotation, ret.scale);
        return ret;
    }

    struct Influence
    {
        int bone = 0;
        float weight = 0.f;
    };

    static void AppendVertexInfluences(SkinnedMesh& mesh, std::vector<Influence> influences)
    {
        std::ranges::sort(influences, [](const Influence& lhs, const Influence& rhs) { return lhs.weight > rhs.weight; });
        influences.resize(4);

        float total = 0.f;
        for (const auto& influence : influences)
        {
            total += influence.weight;
        }
        if (total <= 0.f)
        {
            influences[0].weight = total = 1.f;
        }

        mesh.boneIndices.emplace_back(influences[0].bone, influences[1].bone, influences[2].bone, influences[3].bone);
        mesh.boneWeights.emplace_back(influences[0].weight / total, influences[1].weight / total,
                                      influences[2].weight / total, influences[3].weight / total);
    }

    static std::vector<const ofbx::AnimationCurveNode*> GetCurveNodes(const ofbx::AnimationLayer& layer, const ofbx::Object& node)
    {
        return { layer.getCurveNode(node, "Lcl Translation"),
                 layer.getCurveNode(node, "Lcl Rotation"),
                 layer.getCurveNode(node, "Lcl Scaling") };
    }

    static bool BuildClip(const ofbx::AnimationStack& stack, const std::vector<const ofbx::Object*>& nodes,
                   const math::Mat4& basis, const math::Mat4& inverseBasis, animation::AnimationClip& clip)
    {
        const ofbx::AnimationLayer* layer = stack.getLayer(0);
        if (!layer)
        {
            return false;
        }

        double start = std::numeric_limits<double>::max();
        double end = std::numeric_limits<double>::lowest();
        for (const auto* node : nodes)
        {
            for (const auto* curveNode : GetCurveNodes(*layer, *node))
            {
                for (int axis = 0; curveNode && axis < 3; ++axis)
                {
                    const auto* curve = curveNode->getCurve(axis);
                    if (curve && curve->getKeyCount() > 0)
                    {
                        start = std::min(start, static_cast<double>(curve->getKeyTime()[0]) / FbxTicksPerSecond);
                        end = std::max(end, static_cast<double>(curve->getKeyTime()[curve->getKeyCount() - 1]) / FbxTicksPerSecond);
                    }
                }
            }
        }
        if (end < start)
        {
            return false;
        }

        const std::string_view takeName = stack.name;
        clip.name = takeName.substr(takeName.find_last_of('|') + 1);
        clip.sampleRate = ClipSampleRate;
        clip.duration = static_cast<float>(end - start);

        const int frameCount = static_cast<int>(std::lround(clip.duration * ClipSampleRate)) + 1;
        clip.samples.reserve(frameCount * nodes.size());
        for (int frame = 0; frame < frameCount; ++frame)
        {
            const double time = start + frame / static_cast<double>(ClipSampleRate);
            for (const auto* node : nodes)
            {
                const auto curveNodes = GetCurveNodes(*layer, *node);
                const ofbx::DVec3 translation = curveNodes[0] ? curveNodes[0]->getNodeLocalTransform(time) : node->getLocalTranslation();
                const ofbx::DVec3 rotation = curveNodes[1] ? curveNodes[1]->getNodeLocalTransform(time) : node->getLocalRotation();
                const ofbx::DVec3 scaling = curveNodes[2] ? curveNodes[2]->getNodeLocalTransform(time) : node->getLocalScaling();
                clip.samples.push_back(ToBoneTransform(basis * ToMat4(node->evalLocal(translation, rotation, scaling)) * inverseBasis));
            }
        }

        return true;
    }

    SkinnedModel::SkinnedModel(const SkinnedModel& other)
        : Asset(other)
        , m_Mesh(other.m_Mesh)
        , m_Bones(other.m_Bones)
        , m_Clips(other.m_Clips)
        , m_Material(other.m_Material)
    {
    }

    std::shared_ptr<meta::MetaData> SkinnedModel::CreateMetaData() const
    {
        return std::make_shared<meta::ModelMetaData>(m_Path);
    }

    bool SkinnedModel::IsSkinned(const ofbx::IScene* fbxScene)
    {
        for (int i = 0; i < fbxScene->getMeshCount(); ++i)
        {
            const auto* skin = fbxScene->getMesh(i)->getSkin();
            if (skin && skin->getClusterCount() > 0)
            {
                return true;
            }
        }
        return false;
    }

    std::shared_ptr<SkinnedModel> SkinnedModel::FromFBX(const ofbx::IScene* fbxScene, const std::shared_ptr<meta::ModelMetaData>& meta)
    {
        auto ret = std::make_shared<SkinnedModel>();
        SkinnedMesh& skinnedMesh = ret->m_Mesh;

        const math::Mat4 basis = GetEngineBasis(*fbxScene->getGlobalSettings(), meta->importScale);
        const math::Mat4 inverseBasis = math::Inverse(basis);

        const ofbx::Object* root = fbxScene->getRoot();
        std::vector<const ofbx::Object*> nodes;
        std::map<const ofbx::Object*, math::Mat4> bindGlobals;
        for (int meshIndex = 0; meshIndex < fbxScene->getMeshCount(); ++meshIndex)
        {
            const ofbx::Mesh& mesh = *fbxScene->getMesh(meshIndex);
            const ofbx::Skin* skin = mesh.getSkin();
            if (!skin)
            {
                AddBoneWithAncestors(mesh.getParent() == root ? &mesh : mesh.getParent(), root, nodes);
                continue;
            }

            for (int clusterIndex = 0; clusterIndex < skin->getClusterCount(); ++clusterIndex)
            {
                const ofbx::Cluster& cluster = *skin->getCluster(clusterIndex);
                AddBoneWithAncestors(cluster.getLink(), root, nodes);
                bindGlobals[cluster.getLink()] = ToMat4(cluster.getTransformLinkMatrix());
            }
        }

        if (nodes.size() > MaxBones)
        {
            debug::Log::Error("SkinnedModel::FromFBX - {} bones, the limit is {}.", nodes.size(), MaxBones);
            return ret;
        }

        for (const auto* node : nodes)
        {
            animation::Bone& bone = ret->m_Bones.emplace_back();
            bone.name = node->name;
            bone.parent = FindBone(nodes, node->getParent());

            const auto bindGlobal = bindGlobals.contains(node) ? bindGlobals.at(node) : ToMat4(node->getGlobalTransform());
            bone.inverseBind = basis * math::Inverse(bindGlobal) * inverseBasis;
            bone.bindLocal = ToBoneTransform(basis * ToMat4(node->getLocalTransform()) * inverseBasis);
        }

        math::Vec3 boundsMin = math::Vec3::Max();
        math::Vec3 boundsMax(std::numeric_limits<float>::lowest());

        for (int meshIndex = 0; meshIndex < fbxScene->getMeshCount(); ++meshIndex)
        {
            const ofbx::Mesh& mesh = *fbxScene->getMesh(meshIndex);
            const ofbx::GeometryData& geom = mesh.getGeometryData();
            const ofbx::Vec3Attributes positions = geom.getPositions();
            const ofbx::Vec3Attributes normals = geom.getNormals();
            const ofbx::Vec2Attributes uvs = geom.getUVs();

            std::vector<std::vector<Influence>> influences(positions.values_count);
            math::Mat4 meshBind = ToMat4(mesh.getGlobalTransform()) * ToMat4(mesh.getGeometricMatrix());
            if (const ofbx::Skin* skin = mesh.getSkin())
            {
                for (int clusterIndex = 0; clusterIndex < skin->getClusterCount(); ++clusterIndex)
                {
                    const ofbx::Cluster& cluster = *skin->getCluster(clusterIndex);
                    if (clusterIndex == 0)
                    {
                        meshBind = ToMat4(cluster.getTransformLinkMatrix()) * ToMat4(cluster.getTransformMatrix());
                    }

                    const int bone = FindBone(nodes, cluster.getLink());
                    for (int i = 0; i < cluster.getIndicesCount() && i < cluster.getWeightsCount(); ++i)
                    {
                        influences[cluster.getIndices()[i]].push_back({ bone, static_cast<float>(cluster.getWeights()[i]) });
                    }
                }
            }
            else
            {
                const int bone = FindBone(nodes, mesh.getParent() == root ? &mesh : mesh.getParent());
                for (auto& vertexInfluences : influences)
                {
                    vertexInfluences.push_back({ bone, 1.f });
                }
            }

            const math::Mat4 vertexTransform = basis * meshBind;
            const math::Mat4 normalTransform = math::Transpose(math::Inverse(vertexTransform));

            for (int partitionIndex = 0; partitionIndex < geom.getPartitionCount(); ++partitionIndex)
            {
                const ofbx::GeometryPartition& partition = geom.getPartition(partitionIndex);
                for (int polygonIndex = 0; polygonIndex < partition.polygon_count; ++polygonIndex)
                {
                    const ofbx::GeometryPartition::Polygon& poly = partition.polygons[polygonIndex];
                    for (int i = 1; i + 1 < poly.vertex_count; ++i)
                    {
                        for (const int vertex : { poly.from_vertex, poly.from_vertex + i, poly.from_vertex + i + 1 })
                        {
                            const ofbx::Vec3 p = positions.get(vertex);
                            const math::Vec4 transformed = vertexTransform * math::Vec4(p.x, p.y, p.z, 1.f);
                            const math::Vec3 position(transformed.x, transformed.y, transformed.z);
                            skinnedMesh.vertices.push_back(position);
                            boundsMin = math::Min(boundsMin, position);
                            boundsMax = math::Max(boundsMax, position);

                            math::Vec3 normal(0.f, 1.f, 0.f);
                            if (normals.values)
                            {
                                const ofbx::Vec3 n = normals.get(vertex);
                                const math::Vec4 transformedNormal = normalTransform * math::Vec4(n.x, n.y, n.z, 0.f);
                                const float length = std::sqrt(transformedNormal.x * transformedNormal.x +
                                                               transformedNormal.y * transformedNormal.y +
                                                               transformedNormal.z * transformedNormal.z);
                                if (length > 0.f)
                                {
                                    normal = { transformedNormal.x / length, transformedNormal.y / length, transformedNormal.z / length };
                                }
                            }
                            skinnedMesh.normals.push_back(normal);

                            math::Vec2 uv = {};
                            if (uvs.values)
                            {
                                const ofbx::Vec2 value = uvs.get(vertex);
                                uv = { meta->flipUVX ? 1.f - value.x : value.x, meta->flipUVY ? 1.f - value.y : value.y };
                            }
                            skinnedMesh.uvs.push_back(uv);

                            const int controlPoint = positions.indices ? positions.indices[vertex] : vertex;
                            AppendVertexInfluences(skinnedMesh, influences[controlPoint]);

                            skinnedMesh.indices.push_back(static_cast<uint32_t>(skinnedMesh.vertices.size() - 1));
                        }
                    }
                }
            }
        }

        if (!skinnedMesh.vertices.empty())
        {
            skinnedMesh.obb.center = (boundsMin + boundsMax) / 2.f;
            skinnedMesh.obb.extents = (boundsMax - boundsMin) / 2.f;
        }

        for (int i = 0; i < fbxScene->getAnimationStackCount(); ++i)
        {
            animation::AnimationClip clip;
            if (BuildClip(*fbxScene->getAnimationStack(i), nodes, basis, inverseBasis, clip))
            {
                ret->m_Clips.push_back(std::move(clip));
            }
        }

        return ret;
    }

    const animation::AnimationClip* SkinnedModel::FindClip(const std::string& name) const
    {
        const auto it = std::ranges::find_if(m_Clips, [&name](const animation::AnimationClip& clip) { return clip.name == name; });
        return it != m_Clips.end() ? &*it : nullptr;
    }

    const render::VertexBufferHandle& SkinnedModel::GetVertexBuffer()
    {
        return m_VertexBuffer;
    }

    const render::IndexBufferHandle& SkinnedModel::GetIndexBuffer()
    {
        return m_IndexBuffer;
    }

    void SkinnedModel::SetBuffers(const render::VertexBufferHandle& vertexBuffer, const render::IndexBufferHandle& indexBuffer)
    {
        m_VertexBuffer = vertexBuffer;
        m_IndexBuffer = indexBuffer;
    }
}
