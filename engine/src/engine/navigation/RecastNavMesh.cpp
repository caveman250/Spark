#include "RecastNavMesh.h"

#include "DetourNavMeshBuilder.h"
#include "DetourNavMeshQuery.h"
#include "engine/geo/OBB.h"

namespace se::navigation::util
{
    class RecastBuildContext : public rcContext
    {
    public:
        RecastBuildContext() : rcContext(true)
        {
        }

    protected:
        void doLog(const rcLogCategory, const char* msg, const int) override
        {
            debug::Log::Info("[Recast] %s", msg);
        }
    };

    bool RasterizeOBB(rcContext* context, const geo::OBB& obb, rcHeightfield& heightField, int walkableClimb)
    {
        // Calculate the 8 corners of the OBB based on its center, axes, and extents
        math::Vec3 c[8];
        c[0] = obb.center - obb.axes[0] * obb.extents.x - obb.axes[1] * obb.extents.y - obb.axes[2] * obb.extents.z;
        c[1] = obb.center + obb.axes[0] * obb.extents.x - obb.axes[1] * obb.extents.y - obb.axes[2] * obb.extents.z;
        c[2] = obb.center + obb.axes[0] * obb.extents.x - obb.axes[1] * obb.extents.y + obb.axes[2] * obb.extents.z;
        c[3] = obb.center - obb.axes[0] * obb.extents.x - obb.axes[1] * obb.extents.y + obb.axes[2] * obb.extents.z;
        c[4] = obb.center - obb.axes[0] * obb.extents.x + obb.axes[1] * obb.extents.y - obb.axes[2] * obb.extents.z;
        c[5] = obb.center + obb.axes[0] * obb.extents.x + obb.axes[1] * obb.extents.y - obb.axes[2] * obb.extents.z;
        c[6] = obb.center + obb.axes[0] * obb.extents.x + obb.axes[1] * obb.extents.y + obb.axes[2] * obb.extents.z;
        c[7] = obb.center - obb.axes[0] * obb.extents.x + obb.axes[1] * obb.extents.y + obb.axes[2] * obb.extents.z;

        float verts[8 * 3];
        for (int i = 0; i < 8; ++i)
        {
            verts[i * 3 + 0] = c[i].x;
            verts[i * 3 + 1] = c[i].y;
            verts[i * 3 + 2] = c[i].z;
        }

        // Topology for a cube
        int tris[12 * 3] = {
            0, 1, 2, 0, 2, 3, // Bottom
            4, 6, 5, 4, 7, 6, // Top
            0, 5, 1, 0, 4, 5, // Front
            2, 7, 3, 2, 6, 7, // Back
            0, 3, 7, 0, 7, 4, // Left
            1, 5, 6, 1, 6, 2 // Right
        };

        unsigned char areaIds[12];
        std::fill_n(areaIds, 12, RC_NULL_AREA);

        areaIds[2] = RC_WALKABLE_AREA;
        areaIds[3] = RC_WALKABLE_AREA;

        return rcRasterizeTriangles(context, verts, 8, tris, areaIds, 12, heightField, walkableClimb);
    }

    dtNavMesh* CreateDetourNavMesh(rcPolyMesh* mesh, rcCompactHeightfield* heightField, const rcConfig& config)
    {
        RecastBuildContext context;

        rcPolyMeshDetail* dmesh = rcAllocPolyMeshDetail();
        if (!rcBuildPolyMeshDetail(&context, *mesh, *heightField, config.detailSampleDist, config.detailSampleMaxError,
                                   *dmesh))
        {
            rcFreePolyMeshDetail(dmesh);
            return nullptr;
        }

        dtNavMeshCreateParams params;
        memset(&params, 0, sizeof(params));

        params.verts = mesh->verts;
        params.vertCount = mesh->nverts;
        params.polys = mesh->polys;
        params.polyFlags = mesh->flags;
        params.polyAreas = mesh->areas;
        params.polyCount = mesh->npolys;
        params.nvp = mesh->nvp;

        params.detailMeshes = dmesh->meshes;
        params.detailVerts = dmesh->verts;
        params.detailVertsCount = dmesh->nverts;
        params.detailTris = dmesh->tris;
        params.detailTriCount = dmesh->ntris;

        params.walkableHeight = config.walkableHeight * config.ch;
        params.walkableRadius = config.walkableRadius * config.cs;
        params.walkableClimb = config.walkableClimb * config.ch;

        rcVcopy(params.bmin, mesh->bmin);
        rcVcopy(params.bmax, mesh->bmax);
        params.cs = config.cs;
        params.ch = config.ch;
        params.buildBvTree = true;

        for (int i = 0; i < mesh->npolys; ++i)
        {
            if (mesh->areas[i] == RC_WALKABLE_AREA)
            {
                mesh->flags[i] = 0x01; // Include
            }
        }

        unsigned char* navData = nullptr;
        int navDataSize = 0;

        if (!dtCreateNavMeshData(&params, &navData, &navDataSize))
        {
            rcFreePolyMeshDetail(dmesh);
            return nullptr;
        }

        rcFreePolyMeshDetail(dmesh);

        dtNavMesh* navMesh = dtAllocNavMesh();
        if (!navMesh)
        {
            dtFree(navData);
            return nullptr;
        }

        dtStatus status = navMesh->init(navData, navDataSize, DT_TILE_FREE_DATA);
        if (dtStatusFailed(status))
        {
            dtFreeNavMesh(navMesh);
            return nullptr;
        }

        return navMesh;
    }

    dtNavMesh* BuildNavMeshFromOBBs(const std::vector<geo::OBB>& boxes)
    {
        if (boxes.empty())
        {
            return nullptr;
        }

        RecastBuildContext context = {};

        float worldBoundsMin[3] = {
            std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()
        };
        float worldBoundsMax[3] = {
            -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()
        };

        for (const auto& obb : boxes)
        {
            // Calculate the world-axis extents of this OBB for Recast's grid bounds.
            float axisMax[3] = {0.0f, 0.0f, 0.0f};
            for (int i = 0; i < 3; ++i) // world axis
            {
                for (int j = 0; j < 3; ++j) // obb axis
                {
                    float component = 0.0f;
                    if (i == 0) component = obb.axes[j].x;
                    else if (i == 1) component = obb.axes[j].y;
                    else component = obb.axes[j].z;

                    axisMax[i] += std::abs(obb.extents[j]) * std::abs(component);
                }
            }

            worldBoundsMin[0] = std::min(worldBoundsMin[0], obb.center.x - axisMax[0]);
            worldBoundsMin[1] = std::min(worldBoundsMin[1], obb.center.y - axisMax[1]);
            worldBoundsMin[2] = std::min(worldBoundsMin[2], obb.center.z - axisMax[2]);

            worldBoundsMax[0] = std::max(worldBoundsMax[0], obb.center.x + axisMax[0]);
            worldBoundsMax[1] = std::max(worldBoundsMax[1], obb.center.y + axisMax[1]);
            worldBoundsMax[2] = std::max(worldBoundsMax[2], obb.center.z + axisMax[2]);
        }

        rcConfig config = {};
        memset(&config, 0, sizeof(config));

        config.cs = 0.2f;
        config.ch = 0.2f;

        config.walkableHeight = static_cast<int>(ceilf(2.0f / config.ch));
        config.walkableClimb = static_cast<int>(floorf(0.9f / config.ch));
        config.walkableRadius = static_cast<int>(ceilf(2.47f / config.cs));
        config.walkableSlopeAngle = 45.0f;

        config.maxEdgeLen = static_cast<int>(12.0f / config.cs);
        config.maxSimplificationError = 1.3f;
        config.minRegionArea = rcSqr(8);
        config.mergeRegionArea = rcSqr(20);
        config.maxVertsPerPoly = 6;
        config.detailSampleDist = config.cs * 6.0f;
        config.detailSampleMaxError = config.ch * 1.0f;
        rcVcopy(config.bmin, worldBoundsMin);
        rcVcopy(config.bmax, worldBoundsMax);
        rcCalcGridSize(config.bmin, config.bmax, config.cs, &config.width, &config.height);

        rcHeightfield* heightField = rcAllocHeightfield();
        if (!rcCreateHeightfield(&context, *heightField, config.width, config.height, config.bmin, config.bmax,
                                 config.cs, config.ch))
        {
            rcFreeHeightField(heightField);
            return nullptr;
        }

        for (const auto& obb : boxes)
        {
            if (!RasterizeOBB(&context, obb, *heightField, config.walkableClimb))
            {
                rcFreeHeightField(heightField);
                return nullptr;
            }
        }

        rcFilterLowHangingWalkableObstacles(&context, config.walkableClimb, *heightField);
        rcFilterLedgeSpans(&context, config.walkableHeight, config.walkableClimb, *heightField);
        rcFilterWalkableLowHeightSpans(&context, config.walkableHeight, *heightField);

        rcCompactHeightfield* compactHeightField = rcAllocCompactHeightfield();
        if (!rcBuildCompactHeightfield(&context, config.walkableHeight, config.walkableClimb, *heightField,
                                       *compactHeightField))
        {
            rcFreeHeightField(heightField);
            rcFreeCompactHeightfield(compactHeightField);
            return nullptr;
        }
        rcFreeHeightField(heightField);

        if (!rcErodeWalkableArea(&context, config.walkableRadius, *compactHeightField))
        {
            rcFreeCompactHeightfield(compactHeightField);
            return nullptr;
        }

        if (!rcBuildDistanceField(&context, *compactHeightField) ||
            !rcBuildRegions(&context, *compactHeightField, 0, config.minRegionArea, config.mergeRegionArea))
        {
            rcFreeCompactHeightfield(compactHeightField);
            return nullptr;
        }

        rcContourSet* cset = rcAllocContourSet();
        if (!rcBuildContours(&context, *compactHeightField, config.maxSimplificationError, config.maxEdgeLen, *cset))
        {
            rcFreeCompactHeightfield(compactHeightField);
            rcFreeContourSet(cset);
            return nullptr;
        }

        rcPolyMesh* pmesh = rcAllocPolyMesh();
        if (!rcBuildPolyMesh(&context, *cset, config.maxVertsPerPoly, *pmesh))
        {
            rcFreeCompactHeightfield(compactHeightField);
            rcFreeContourSet(cset);
            rcFreePolyMesh(pmesh);
            return nullptr;
        }

        dtNavMesh* ret = CreateDetourNavMesh(pmesh, compactHeightField, config);

        rcFreePolyMesh(pmesh);
        rcFreeCompactHeightfield(compactHeightField);
        rcFreeContourSet(cset);

        return ret;
    }

    inline bool CheckLineOfSight(
    dtNavMeshQuery& query,
    const dtQueryFilter* filter,
    const se::math::Vec3& from,
    const se::math::Vec3& to
) {
        // 1. Sanity check input coordinates
        if (std::isnan(from.x) || std::isnan(from.y) || std::isnan(from.z) ||
            std::isnan(to.x)   || std::isnan(to.y)   || std::isnan(to.z)) {
            return false;
            }

        float extents[3] = { 2.0f, 4.0f, 2.0f }; // Must match agent size scale
        float startPt[3] = { from.x, from.y, from.z };
        float endPt[3]   = { to.x,   to.y,   to.z };

        dtPolyRef startRef = 0;
        float nearestPt[3];

        dtStatus status = query.findNearestPoly(startPt, extents, filter, &startRef, nearestPt);

        // CRITICAL: Must check BOTH status and startRef!
        if (dtStatusFailed(status) || !startRef) {
            return false;
        }

        dtRaycastHit hit;
        // CRITICAL: Max path size parameter (5th argument)
        // If you pass '0' for max path, ensure you don't pass an uninitialized hit buffer pointer.
        status = query.raycast(startRef, nearestPt, endPt, filter, 0, &hit);

        if (dtStatusFailed(status)) {
            return false;
        }

        return (hit.t == FLT_MAX || hit.t >= 1.0f);
    }

    std::deque<math::Vec3> FindPath(dtNavMesh* navMesh,
                                    const math::Vec3& startPos,
                                    const math::Vec3& endPos,
                                    float distanceThreshold,
                                    bool requireLineOfSight)
    {
        std::deque<math::Vec3> path;
        if (!navMesh)
        {
            return path;
        }

        dtNavMeshQuery query;
        if (dtStatusFailed(query.init(navMesh, 2048)))
        {
            return path;
        }

        dtQueryFilter filter;
        filter.setIncludeFlags(0xffff);
        filter.setExcludeFlags(0);

        math::Vec3 extents = {3.0f, 10.0f, 3.0f};

        math::Vec3 startPoint = {startPos.x, startPos.y, startPos.z};
        math::Vec3 endPoint = {endPos.x, endPos.y, endPos.z};

        dtPolyRef startRef = 0;
        dtPolyRef endRef = 0;
        math::Vec3 nearestStart;
        math::Vec3 nearestEnd;

        query.findNearestPoly(&startPoint.x, &extents.x, &filter, &startRef, &nearestStart.x);
        query.findNearestPoly(&endPoint.x, &extents.x, &filter, &endRef, &nearestEnd.x);

        if (!startRef || !endRef)
        {
            return path;
        }

        static const int MAX_POLYS = 256;
        dtPolyRef polyPath[MAX_POLYS];
        int pathCount = 0;

        dtStatus status = query.findPath(startRef, endRef, &nearestStart.x, &nearestEnd.x,
                                         &filter, polyPath, &pathCount, MAX_POLYS);

        if (dtStatusFailed(status) || pathCount == 0)
        {
            return path;
        }

        float straightPath[MAX_POLYS * 3];
        unsigned char straightPathFlags[MAX_POLYS];
        dtPolyRef straightPathPolys[MAX_POLYS];
        int straightPathCount = 0;

        status = query.findStraightPath(&nearestStart.x, &nearestEnd.x,
            polyPath, pathCount,
            straightPath, straightPathFlags, straightPathPolys,
            &straightPathCount, MAX_POLYS,
            DT_STRAIGHTPATH_AREA_CROSSINGS);

        if (dtStatusFailed(status) || straightPathCount == 0)
        {
            return path;
        }

        for (int i = 0; i < straightPathCount; ++i)
        {
            path.push_back(
       {
                straightPath[i * 3 + 0],
                straightPath[i * 3 + 1],
                straightPath[i * 3 + 2]
            });
        }

        bool directLOS = !requireLineOfSight || CheckLineOfSight(query, &filter, startPos, endPos);

        if ((distanceThreshold <= 0.0f || path.size() < 2) && directLOS)
        {
            return path;
        }

        float totalLength = 0.0f;
        std::vector<float> segmentLengths = {};
        segmentLengths.reserve(path.size() - 1);

        for (size_t i = 0; i < path.size() - 1; ++i)
        {
            float dx = path[i + 1].x - path[i].x;
            float dy = path[i + 1].y - path[i].y;
            float dz = path[i + 1].z - path[i].z;
            float len = std::sqrt(dx * dx + dy * dy + dz * dz);
            segmentLengths.push_back(len);
            totalLength += len;
        }

        float targetWalkDistance = totalLength - distanceThreshold;
        if (targetWalkDistance <= 0.0f)
        {
            if (directLOS)
            {
                return {};
            }

            return path;
        }

        std::deque<math::Vec3> trimmedPath;
        trimmedPath.push_back(path[0]);
        float currentDist = 0.0f;
        for (size_t i = 0; i < segmentLengths.size(); ++i)
        {
            float segmentLength = segmentLengths[i];

            if (currentDist + segmentLength < targetWalkDistance)
            {
                currentDist += segmentLength;
                trimmedPath.push_back(path[i + 1]);
            }
            else
            {
                float remaining = targetWalkDistance - currentDist;
                float fraction = (segmentLength > 0.0001f) ? remaining / segmentLength : 0.0f;

                math::Vec3 interpolatedPoint;
                interpolatedPoint.x = path[i].x + (path[i + 1].x - path[i].x) * fraction;
                interpolatedPoint.y = path[i].y + (path[i + 1].y - path[i].y) * fraction;
                interpolatedPoint.z = path[i].z + (path[i + 1].z - path[i].z) * fraction;

                trimmedPath.push_back(interpolatedPoint);
                break;
            }
        }

        math::Vec3 proposedStopPoint = trimmedPath.back();
        bool stoppingPointHasLOS = !requireLineOfSight || CheckLineOfSight(query, &filter, proposedStopPoint, endPos);

        if (!stoppingPointHasLOS)
        {
            return path;
        }

        return trimmedPath;
    }
}
