#include "Navigation/RecastNavMeshGenerator.h"

#include "Core/Literals/AngleFunctions.h"
#include "Engine/Navigation/ARecastNavMesh.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace Engine {

    namespace {

        constexpr int MaxTiles{1 << 14};
        constexpr int TileAndPolyBits{22};
        constexpr int MaxPaddedTileSide{1024};
        constexpr int MaxWalkableRadius{127};

        bool ConfigureBuild(const Engine::ARecastNavMesh& NavData, Engine::FRecastBuildSettings& Settings, Core::FString& Error) {
            auto& Config{Settings.mConfig};
            Config.cs = NavData.GetCellSize().GetBase();
            Config.ch = NavData.GetCellHeight().GetBase();
            Config.tileSize = NavData.GetTileSizeInCells();
            Config.walkableSlopeAngle = Core::Math::ToDegrees(NavData.GetMaxSlopeAngle());
            Settings.mAgentHeight = NavData.GetAgentHeight().GetBase();
            Settings.mAgentRadius = NavData.GetAgentRadius().GetBase();
            Settings.mTileWorldSize = Config.cs * static_cast<float>(Config.tileSize);
            const float MaxStepHeight{NavData.GetMaxStepHeight().GetBase()};

            if (!std::isfinite(Settings.mTileWorldSize) || !std::isfinite(Config.ch) || !std::isfinite(Settings.mAgentHeight) || !std::isfinite(Settings.mAgentRadius) || !std::isfinite(MaxStepHeight) || !std::isfinite(Config.walkableSlopeAngle) || Config.cs <= 0.0f || Config.ch <= 0.0f || Config.tileSize <= 0 || Settings.mTileWorldSize <= 0.0f || Settings.mAgentHeight <= 0.0f || Settings.mAgentRadius < 0.0f || MaxStepHeight < 0.0f || Config.walkableSlopeAngle < 0.0f || Config.walkableSlopeAngle >= 90.0f) {
                Error = "Invalid NavMesh agent or tile settings.";

                return false;
            }

            const float HeightCells{std::ceil(Settings.mAgentHeight / Config.ch)};
            const float ClimbCells{std::floor(MaxStepHeight / Config.ch)};
            const float RadiusCells{std::ceil(Settings.mAgentRadius / Config.cs)};

            if (HeightCells < 3.0f || HeightCells >= RC_SPAN_MAX_HEIGHT || ClimbCells >= RC_SPAN_MAX_HEIGHT || RadiusCells > MaxWalkableRadius) {
                Error = "NavMesh agent dimensions are outside the Recast voxel limits for this cell size.";

                return false;
            }

            Config.walkableHeight = static_cast<int>(HeightCells);
            Config.walkableClimb = static_cast<int>(ClimbCells);
            Config.walkableRadius = static_cast<int>(RadiusCells);
            Config.borderSize = Config.walkableRadius + 3;

            if (Config.tileSize > MaxPaddedTileSide - 2 * Config.borderSize) {
                Error = "The padded NavMesh tile exceeds 1024 cells per side.";

                return false;
            }

            Config.width = Config.tileSize + 2 * Config.borderSize;
            Config.height = Config.width;
            Config.maxEdgeLen = Config.tileSize;
            Config.maxSimplificationError = 1.3f;
            Config.mergeRegionArea = 20 * 20;
            Config.maxVertsPerPoly = DT_VERTS_PER_POLYGON;
            Config.detailSampleDist = 6.0f * Config.cs;
            Config.detailSampleMaxError = Config.ch;

            return true;
        }

        bool CollectTiles(const Core::TArray<FBox>& Bounds, float TileWorldSize, std::set<std::pair<int, int>>& Tiles) {
            constexpr double MinCoordinate{static_cast<double>(std::numeric_limits<int>::min())};
            constexpr double MaxCoordinate{static_cast<double>(std::numeric_limits<int>::max())};

            for (const auto& Box : Bounds) {
                const double FirstX{std::floor(static_cast<double>(Box.mMinimum.x) / TileWorldSize)};
                const double FirstY{std::floor(static_cast<double>(Box.mMinimum.z) / TileWorldSize)};
                const double EndX{std::ceil(static_cast<double>(Box.mMaximum.x) / TileWorldSize)};
                const double EndY{std::ceil(static_cast<double>(Box.mMaximum.z) / TileWorldSize)};

                if (FirstX < MinCoordinate || FirstY < MinCoordinate || EndX > MaxCoordinate || EndY > MaxCoordinate || (EndX - FirstX) * (EndY - FirstY) > MaxTiles) {
                    return false;
                }

                for (int X{static_cast<int>(FirstX)}; X < static_cast<int>(EndX); ++X) {
                    for (int Y{static_cast<int>(FirstY)}; Y < static_cast<int>(EndY); ++Y) {
                        Tiles.emplace(X, Y);

                        if (Tiles.size() > MaxTiles) {
                            return false;
                        }
                    }
                }
            }

            return true;
        }

    }

    bool FRecastNavMeshGenerator::Build(const Engine::UWorld& World, const Engine::ARecastNavMesh& NavData, const Core::TArray<FBox>& Bounds, Engine::FDetourNavMeshPtr& OutMesh, Core::FString& Error) {
        Engine::FRecastBuildSettings Settings{};

        if (!ConfigureBuild(NavData, Settings, Error)) {
            return false;
        }

        Core::TArray<FBox> RecastBounds{};
        RecastBounds.reserve(Bounds.size());
        float MinHeight{std::numeric_limits<float>::infinity()};
        float MaxHeight{-std::numeric_limits<float>::infinity()};

        for (const auto& Box : Bounds) {
            if (!Box.mMinimum.IsFinite() || !Box.mMaximum.IsFinite() || Box.mMinimum.x >= Box.mMaximum.x || Box.mMinimum.y >= Box.mMaximum.y || Box.mMinimum.z >= Box.mMaximum.z) {
                Error = "Invalid NavMesh bounds.";

                return false;
            }

            const FVector A{Engine::ToRecastPosition(Box.mMinimum)};
            const FVector B{Engine::ToRecastPosition(Box.mMaximum)};
            RecastBounds.emplace_back(A.Min(B), A.Max(B));
            MinHeight = std::min(MinHeight, RecastBounds.back().mMinimum.y);
            MaxHeight = std::max(MaxHeight, RecastBounds.back().mMaximum.y);
        }

        std::set<std::pair<int, int>> Tiles{};

        if (!CollectTiles(RecastBounds, Settings.mTileWorldSize, Tiles)) {
            Error = "NavMesh bounds exceed the Detour tile coordinate or tile count limits.";

            return false;
        }

        auto& Config{Settings.mConfig};
        Config.bmin[1] = std::floor(MinHeight / Config.ch) * Config.ch - Config.ch;
        Config.bmax[1] = std::ceil(MaxHeight / Config.ch) * Config.ch + static_cast<float>(Config.walkableHeight + 1) * Config.ch;
        const float VerticalCells{(Config.bmax[1] - Config.bmin[1]) / Config.ch};

        if (!std::isfinite(VerticalCells) || VerticalCells <= 0.0f || VerticalCells >= RC_SPAN_MAX_HEIGHT) {
            Error = "The combined NavMesh bounds exceed the Recast heightfield range. Increase Cell Height or reduce the bounds height.";

            return false;
        }

        Core::TArray<Engine::FRecastGeometry> Geometry{};

        if (!Engine::CollectRecastGeometry(World, Geometry, Error)) {
            return false;
        }

        Engine::FDetourNavMeshPtr Mesh{dtAllocNavMesh(), dtFreeNavMesh};
        const int TileBits{static_cast<int>(std::bit_width(static_cast<unsigned int>(Tiles.size() - 1)))};
        dtNavMeshParams Params{};
        Params.orig[1] = Config.bmin[1];
        Params.tileWidth = Settings.mTileWorldSize;
        Params.tileHeight = Settings.mTileWorldSize;
        Params.maxTiles = 1 << TileBits;
        Params.maxPolys = 1 << (TileAndPolyBits - TileBits);

        if (Mesh == nullptr || dtStatusFailed(Mesh->init(&Params))) {
            Error = "Could not initialize the Detour navigation mesh.";

            return false;
        }

        bool HasWalkableTiles{};

        for (const auto& [X, Y] : Tiles) {
            if (!Engine::FRecastTileGenerator::Build(Settings, RecastBounds, Geometry, X, Y, *Mesh, Error)) {
                Error = "NavMesh tile (" + std::to_string(X) + ", " + std::to_string(Y) + "): " + Error;

                return false;
            }

            HasWalkableTiles |= Mesh->getTileAt(X, Y, 0) != nullptr;
        }

        OutMesh = HasWalkableTiles ? std::move(Mesh) : Engine::FDetourNavMeshPtr{nullptr, dtFreeNavMesh};

        return true;
    }

}
