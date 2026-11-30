#include "Navigation/RecastNavMeshGenerator.h"

#include <recastnavigation/DetourNavMeshBuilder.h>

#include <algorithm>

namespace Engine {

    namespace {

        bool OverlapsTile(const FBox& Bounds, const rcConfig& Config) {
            return Bounds.mMinimum.x <= Config.bmax[0] && Bounds.mMaximum.x >= Config.bmin[0] && Bounds.mMinimum.y <= Config.bmax[1] && Bounds.mMaximum.y >= Config.bmin[1] && Bounds.mMinimum.z <= Config.bmax[2] && Bounds.mMaximum.z >= Config.bmin[2];
        }

        bool ContainsPoint(const FBox& Box, const FVector& Point) {
            return Point.x >= Box.mMinimum.x && Point.x <= Box.mMaximum.x && Point.y >= Box.mMinimum.y && Point.y <= Box.mMaximum.y && Point.z >= Box.mMinimum.z && Point.z <= Box.mMaximum.z;
        }

        bool IsInsideSolid(const FVector& Point, const Engine::FRecastGeometry& Shape) {
            return ContainsPoint(Shape.mBounds, Point) && std::ranges::all_of(Shape.mBoundaryPlanes, [&Point](const FVector4& Plane) {
                return Plane.x * Point.x + Plane.y * Point.y + Plane.z * Point.z + Plane.w < 0.0f;
            });
        }

        void FilterWalkableSpans(rcCompactHeightfield& Field, const Core::TArray<FBox>& Bounds, const Core::TArray<const Engine::FRecastGeometry*>& Geometry) {
            for (int Z{}; Z < Field.height; ++Z) {
                const float WorldZ{Field.bmin[2] + (static_cast<float>(Z) + 0.5f) * Field.cs};

                for (int X{}; X < Field.width; ++X) {
                    const float WorldX{Field.bmin[0] + (static_cast<float>(X) + 0.5f) * Field.cs};
                    const rcCompactCell& Cell{Field.cells[X + Z * Field.width]};

                    for (unsigned int Index{Cell.index}; Index < Cell.index + Cell.count; ++Index) {
                        const float WorldY{Field.bmin[1] + static_cast<float>(Field.spans[Index].y) * Field.ch};
                        const FVector Surface{WorldX, WorldY, WorldZ};
                        const FVector Probe{WorldX, WorldY + 0.01f * Field.ch, WorldZ};
                        const bool InsideBounds{std::ranges::any_of(Bounds, [&Surface](const FBox& Box) {
                            return ContainsPoint(Box, Surface);
                        })};

                        if (!InsideBounds || std::ranges::any_of(Geometry, [&Probe](const Engine::FRecastGeometry* Shape) {
                            return IsInsideSolid(Probe, *Shape);
                        })) {
                            Field.areas[Index] = RC_NULL_AREA;
                        }
                    }
                }
            }
        }

    }

    bool FRecastTileGenerator::Build(const Engine::FRecastBuildSettings& Settings, const Core::TArray<FBox>& Bounds, const Core::TArray<Engine::FRecastGeometry>& Geometry, int TileX, int TileY, dtNavMesh& NavMesh, Core::FString& Error) {
        rcConfig Config{Settings.mConfig};
        const float Padding{static_cast<float>(Config.borderSize) * Config.cs};
        Config.bmin[0] = static_cast<float>(TileX) * Settings.mTileWorldSize - Padding;
        Config.bmin[2] = static_cast<float>(TileY) * Settings.mTileWorldSize - Padding;
        Config.bmax[0] = static_cast<float>(static_cast<double>(TileX) + 1.0) * Settings.mTileWorldSize + Padding;
        Config.bmax[2] = static_cast<float>(static_cast<double>(TileY) + 1.0) * Settings.mTileWorldSize + Padding;

        Core::TArray<const Engine::FRecastGeometry*> Input{};

        for (const auto& Shape : Geometry) {
            if (OverlapsTile(Shape.mBounds, Config)) {
                Input.push_back(&Shape);
            }
        }

        if (Input.empty()) {
            return true;
        }

        Core::TArray<FBox> TileBounds{};

        for (const auto& Box : Bounds) {
            if (OverlapsTile(Box, Config)) {
                TileBounds.push_back(Box);
            }
        }

        rcContext Context{false};
        const std::unique_ptr<rcHeightfield, decltype(&rcFreeHeightField)> Solid{rcAllocHeightfield(), rcFreeHeightField};

        if (Solid == nullptr || !rcCreateHeightfield(&Context, *Solid, Config.width, Config.height, Config.bmin, Config.bmax, Config.cs, Config.ch)) {
            Error = "Could not allocate the Recast heightfield.";

            return false;
        }

        Core::TArray<unsigned char> Areas{};

        for (const auto* Shape : Input) {
            const int VertexCount{static_cast<int>(Shape->mVertices.size() / 3)};
            const int TriangleCount{static_cast<int>(Shape->mIndices.size() / 3)};
            Areas.assign(TriangleCount, RC_NULL_AREA);
            rcMarkWalkableTriangles(&Context, Config.walkableSlopeAngle, Shape->mVertices.data(), VertexCount, Shape->mIndices.data(), TriangleCount, Areas.data());

            if (!rcRasterizeTriangles(&Context, Shape->mVertices.data(), VertexCount, Shape->mIndices.data(), Areas.data(), TriangleCount, *Solid, Config.walkableClimb)) {
                Error = "Could not rasterize collision geometry.";

                return false;
            }
        }

        rcFilterLowHangingWalkableObstacles(&Context, Config.walkableClimb, *Solid);
        rcFilterLedgeSpans(&Context, Config.walkableHeight, Config.walkableClimb, *Solid);
        rcFilterWalkableLowHeightSpans(&Context, Config.walkableHeight, *Solid);

        const std::unique_ptr<rcCompactHeightfield, decltype(&rcFreeCompactHeightfield)> Compact{rcAllocCompactHeightfield(), rcFreeCompactHeightfield};

        if (Compact == nullptr || !rcBuildCompactHeightfield(&Context, Config.walkableHeight, Config.walkableClimb, *Solid, *Compact)) {
            Error = "Could not compact the Recast heightfield.";

            return false;
        }

        if (Compact->spanCount == 0) {
            return true;
        }

        FilterWalkableSpans(*Compact, TileBounds, Input);

        if (!rcErodeWalkableArea(&Context, Config.walkableRadius, *Compact) || !rcBuildRegionsMonotone(&Context, *Compact, Config.borderSize, Config.minRegionArea, Config.mergeRegionArea)) {
            Error = "Could not erode or partition the walkable areas.";

            return false;
        }

        const std::unique_ptr<rcContourSet, decltype(&rcFreeContourSet)> Contours{rcAllocContourSet(), rcFreeContourSet};

        if (Contours == nullptr || !rcBuildContours(&Context, *Compact, Config.maxSimplificationError, Config.maxEdgeLen, *Contours)) {
            Error = "Could not build tile contours.";

            return false;
        }

        if (Contours->nconts == 0) {
            return true;
        }

        const std::unique_ptr<rcPolyMesh, decltype(&rcFreePolyMesh)> Polygons{rcAllocPolyMesh(), rcFreePolyMesh};

        if (Polygons == nullptr || !rcBuildPolyMesh(&Context, *Contours, Config.maxVertsPerPoly, *Polygons)) {
            Error = "Could not build tile polygons.";

            return false;
        }

        if (Polygons->npolys == 0) {
            return true;
        }

        if (Polygons->npolys > NavMesh.getParams()->maxPolys) {
            Error = "The tile has too many polygons for the Detour mesh.";

            return false;
        }

        const std::unique_ptr<rcPolyMeshDetail, decltype(&rcFreePolyMeshDetail)> Detail{rcAllocPolyMeshDetail(), rcFreePolyMeshDetail};

        if (Detail == nullptr || !rcBuildPolyMeshDetail(&Context, *Polygons, *Compact, Config.detailSampleDist, Config.detailSampleMaxError, *Detail)) {
            Error = "Could not build the tile detail mesh.";

            return false;
        }

        for (int Index{}; Index < Polygons->npolys; ++Index) {
            Polygons->areas[Index] = 0;
            Polygons->flags[Index] = 1;
        }

        dtNavMeshCreateParams Params{};
        Params.verts = Polygons->verts;
        Params.vertCount = Polygons->nverts;
        Params.polys = Polygons->polys;
        Params.polyAreas = Polygons->areas;
        Params.polyFlags = Polygons->flags;
        Params.polyCount = Polygons->npolys;
        Params.nvp = Polygons->nvp;
        Params.detailMeshes = Detail->meshes;
        Params.detailVerts = Detail->verts;
        Params.detailVertsCount = Detail->nverts;
        Params.detailTris = Detail->tris;
        Params.detailTriCount = Detail->ntris;
        Params.tileX = TileX;
        Params.tileY = TileY;
        Params.walkableHeight = Settings.mAgentHeight;
        Params.walkableRadius = Settings.mAgentRadius;
        Params.walkableClimb = static_cast<float>(Config.walkableClimb) * Config.ch;
        Params.cs = Config.cs;
        Params.ch = Config.ch;
        Params.buildBvTree = true;
        std::copy_n(Polygons->bmin, 3, Params.bmin);
        std::copy_n(Polygons->bmax, 3, Params.bmax);

        unsigned char* Data{};
        int DataSize{};

        if (!dtCreateNavMeshData(&Params, &Data, &DataSize)) {
            Error = "Could not create Detour tile data.";

            return false;
        }

        Engine::FDetourTileDataPtr TileData{Data, dtFree};

        if (dtStatusFailed(NavMesh.addTile(TileData.get(), DataSize, DT_TILE_FREE_DATA, 0, nullptr))) {
            Error = "Could not insert the tile into the Detour navigation mesh.";

            return false;
        }

        TileData.release();

        return true;
    }

}
