#include "MeshUtil.h"
#include "engine/ecs/components/MeshComponent.h"
#include "engine/render/Renderer.h"

namespace se::ecs::util
{
    void InitMeshComponentFromMesh(components::MeshComponent* meshComp, const asset::StaticMesh& mesh)
    {
        meshComp->vertexBuffer = render::Renderer::Get<render::Renderer>()->CreateVertexBuffer(mesh);
        meshComp->indexBuffer = render::Renderer::Get<render::Renderer>()->CreateIndexBuffer(mesh);
        meshComp->obb = mesh.obb;
    }

    void InitMeshComponentFromRecast(components::MeshComponent* meshComp, const dtNavMesh* mesh)
    {
        asset::StaticMesh staticMesh = {};

        int maxTiles = mesh->getMaxTiles();

        for (int i = 0; i < maxTiles; ++i) {
            const dtMeshTile* tile = mesh->getTile(i);
            if (!tile || !tile->header || tile->header->polyCount == 0) continue;

            for (int p = 0; p < tile->header->polyCount; ++p) {
                const dtPoly* poly = &tile->polys[p];

                // Ignore off-mesh connections if any
                if (poly->getType() == DT_POLYTYPE_OFFMESH_CONNECTION) continue;

                // Pick a color based on area ID or tile index
                //uint32_t color = 0x4000A0FF; // Semi-transparent blue (ABGR/RGBA depending on API)

                uint32_t baseIndex = static_cast<uint32_t>(staticMesh.vertices.size());

                // 1. Extract polygon vertices
                for (int v = 0; v < poly->vertCount; ++v) {
                    const float* vert = &tile->verts[poly->verts[v] * 3];
                    staticMesh.vertices.push_back({ vert[0], vert[1], vert[2] });
                }

                // 2. Triangulate convex polygon (Triangle Fan)
                for (int t = 2; t < poly->vertCount; ++t) {
                    staticMesh.indices.push_back(baseIndex);
                    staticMesh.indices.push_back(baseIndex + t - 1);
                    staticMesh.indices.push_back(baseIndex + t);
                }
            }
        }
        meshComp->vertexBuffer = render::Renderer::Get<render::Renderer>()->CreateVertexBuffer(staticMesh);
        meshComp->indexBuffer = render::Renderer::Get<render::Renderer>()->CreateIndexBuffer(staticMesh);
        if (!staticMesh.vertices.empty())
        {
            math::Vec3 min = math::Vec3::Max();
            math::Vec3 max(std::numeric_limits<float>::lowest());
            for (const auto& vertex : staticMesh.vertices)
            {
                min = math::Min(min, vertex);
                max = math::Max(max, vertex);
            }
            staticMesh.obb.center = (min + max) / 2.f;
            staticMesh.obb.extents = (max - min) / 2.f;
        }
        meshComp->obb = staticMesh.obb;
    }
}
