#include "Engine/Navigation/ARecastNavMesh.h"

#include "Core/Literals/UnitLiterals.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Navigation/RecastNavMeshGenerator.h"

#include <recastnavigation/DetourNavMeshQuery.h>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace Core::Literals;

namespace Engine {

    class FPImplRecastNavMesh {
    public:
        FPImplRecastNavMesh(Engine::FDetourNavMeshPtr Mesh, float HorizontalExtent, float VerticalExtent);

    public:
        bool InitializeQuery();
        Engine::FNavigationPath FindPath(const FVector& Start, const FVector& Goal) const;
        void Draw(Engine::FPrimitiveDrawInterface& DrawInterface) const;

    private:
        Engine::FDetourNavMeshPtr mMesh{nullptr, dtFreeNavMesh};
        std::unique_ptr<dtNavMeshQuery, decltype(&dtFreeNavMeshQuery)> mQuery{nullptr, dtFreeNavMeshQuery};
        float mHorizontalExtent{};
        float mVerticalExtent{};
    };

    namespace {

        constexpr int MaxQueryNodes{4096};

        bool IsQueryLimitExceeded(dtStatus Status) {
            return dtStatusDetail(Status, DT_BUFFER_TOO_SMALL) || dtStatusDetail(Status, DT_OUT_OF_NODES);
        }

        bool IsWithinProjectionExtent(const float* Position, const float* Projected, const float* Extents) {
            return std::abs(Projected[0] - Position[0]) <= Extents[0] && std::abs(Projected[1] - Position[1]) <= Extents[1] && std::abs(Projected[2] - Position[2]) <= Extents[2];
        }

    }

    FPImplRecastNavMesh::FPImplRecastNavMesh(Engine::FDetourNavMeshPtr Mesh, float HorizontalExtent, float VerticalExtent)
		: mMesh{std::move(Mesh)},
		  mQuery{dtAllocNavMeshQuery(), dtFreeNavMeshQuery},
		  mHorizontalExtent{HorizontalExtent},
		  mVerticalExtent{VerticalExtent} {
    }

    bool FPImplRecastNavMesh::InitializeQuery() {
        return mQuery != nullptr && dtStatusSucceed(mQuery->init(mMesh.get(), MaxQueryNodes));
    }

    Engine::FNavigationPath FPImplRecastNavMesh::FindPath(const FVector& Start, const FVector& Goal) const {
        if (!Start.IsFinite() || !Goal.IsFinite()) {
            return {Engine::ENavigationPathStatus::Failed};
        }

        const FVector RecastStart{Engine::ToRecastPosition(Start)};
        const FVector RecastGoal{Engine::ToRecastPosition(Goal)};
        const float StartPosition[]{RecastStart.x, RecastStart.y, RecastStart.z};
        const float GoalPosition[]{RecastGoal.x, RecastGoal.y, RecastGoal.z};
        const float Extents[]{mHorizontalExtent, mVerticalExtent, mHorizontalExtent};
        const dtQueryFilter Filter{};
        dtPolyRef StartRef{};
        dtPolyRef GoalRef{};
        float ProjectedStart[3]{};
        float ProjectedGoal[3]{};

        if (dtStatusFailed(mQuery->findNearestPoly(StartPosition, Extents, &Filter, &StartRef, ProjectedStart))) {
            return {Engine::ENavigationPathStatus::Failed};
        }

        if (StartRef == 0 || !IsWithinProjectionExtent(StartPosition, ProjectedStart, Extents)) {
            return {Engine::ENavigationPathStatus::StartOutsideNavMesh};
        }

        if (dtStatusFailed(mQuery->findNearestPoly(GoalPosition, Extents, &Filter, &GoalRef, ProjectedGoal))) {
            return {Engine::ENavigationPathStatus::Failed};
        }

        if (GoalRef == 0 || !IsWithinProjectionExtent(GoalPosition, ProjectedGoal, Extents)) {
            return {Engine::ENavigationPathStatus::GoalOutsideNavMesh};
        }

        Core::TArray<dtPolyRef> Corridor{};
        Corridor.resize(MaxQueryNodes);
        int CorridorCount{};
        const dtStatus PathStatus{mQuery->findPath(StartRef, GoalRef, ProjectedStart, ProjectedGoal, &Filter, Corridor.data(), &CorridorCount, MaxQueryNodes)};

        if (IsQueryLimitExceeded(PathStatus)) {
            return {Engine::ENavigationPathStatus::QueryLimitExceeded};
        }

        if (dtStatusFailed(PathStatus)) {
            return {Engine::ENavigationPathStatus::Failed};
        }

        if (CorridorCount == 0) {
            return {Engine::ENavigationPathStatus::Unreachable};
        }

        const dtPolyRef LastPolygon{Corridor[CorridorCount - 1]};
        const bool IsPartial{dtStatusDetail(PathStatus, DT_PARTIAL_RESULT) || LastPolygon != GoalRef};
        float ClosestGoal[3]{};

        if (IsPartial && dtStatusFailed(mQuery->closestPointOnPoly(LastPolygon, ProjectedGoal, ClosestGoal, nullptr))) {
            return {Engine::ENavigationPathStatus::Failed};
        }

        const int MaxPoints{CorridorCount + 2};
        Core::TArray<float> StraightPath{};
        StraightPath.resize(static_cast<size_t>(MaxPoints) * 3);
        int PointCount{};
        const dtStatus StraightStatus{mQuery->findStraightPath(ProjectedStart, IsPartial ? ClosestGoal : ProjectedGoal, Corridor.data(), CorridorCount, StraightPath.data(), nullptr, nullptr, &PointCount, MaxPoints)};

        if (IsQueryLimitExceeded(StraightStatus)) {
            return {Engine::ENavigationPathStatus::QueryLimitExceeded};
        }

        if (dtStatusFailed(StraightStatus) || PointCount == 0) {
            return {Engine::ENavigationPathStatus::Failed};
        }

        Engine::FNavigationPath Result{IsPartial ? Engine::ENavigationPathStatus::Partial : Engine::ENavigationPathStatus::Complete};
        Result.mPoints.reserve(PointCount);

        for (int Index{}; Index < PointCount; ++Index) {
            Result.mPoints.push_back(Engine::FromRecastPosition(StraightPath.data() + Index * 3));
        }

        return Result;
    }

    void FPImplRecastNavMesh::Draw(Engine::FPrimitiveDrawInterface& DrawInterface) const {
        const dtNavMesh& Mesh{*mMesh};
        const FVector Offset{0.0f, 0.0f, (0.03_m).GetBase()};
        const FVector PolygonColor{0.26f, 0.83f, 0.38f};
        const FVector TileColor{0.28f, 0.75f, 1.0f};

        for (int TileIndex{}; TileIndex < Mesh.getMaxTiles(); ++TileIndex) {
            const dtMeshTile* Tile{Mesh.getTile(TileIndex)};

            if (Tile->header == nullptr) {
                continue;
            }

            for (int PolygonIndex{}; PolygonIndex < Tile->header->polyCount; ++PolygonIndex) {
                const dtPoly& Polygon{Tile->polys[PolygonIndex]};

                for (int Edge{}; Edge < Polygon.vertCount; ++Edge) {
                    const FVector A{Engine::FromRecastPosition(Tile->verts + Polygon.verts[Edge] * 3) + Offset};
                    const FVector B{Engine::FromRecastPosition(Tile->verts + Polygon.verts[(Edge + 1) % Polygon.vertCount] * 3) + Offset};
                    const bool TileEdge{(Polygon.neis[Edge] & DT_EXT_LINK) != 0};
                    DrawInterface.DrawLine(A, B, TileEdge ? TileColor : PolygonColor, true, TileEdge ? 2.0f : 1.0f);
                }
            }
        }
    }

    ARecastNavMesh::ARecastNavMesh()
		: mAgentRadius{0.35_m},
		  mAgentHeight{1.8_m},
		  mMaxStepHeight{0.45_m},
		  mMaxSlopeAngle{45_deg},
		  mCellSize{0.2_m},
		  mCellHeight{0.1_m},
		  mTileSizeInCells{64} {
    }

    ARecastNavMesh::~ARecastNavMesh() = default;

    Core::FLength ARecastNavMesh::GetAgentRadius() const {
        return mAgentRadius;
    }

    Core::FLength ARecastNavMesh::GetAgentHeight() const {
        return mAgentHeight;
    }

    Core::FLength ARecastNavMesh::GetMaxStepHeight() const {
        return mMaxStepHeight;
    }

    Core::FAngle ARecastNavMesh::GetMaxSlopeAngle() const {
        return mMaxSlopeAngle;
    }

    Core::FLength ARecastNavMesh::GetCellSize() const {
        return mCellSize;
    }

    Core::FLength ARecastNavMesh::GetCellHeight() const {
        return mCellHeight;
    }

    Int32 ARecastNavMesh::GetTileSizeInCells() const {
        return mTileSizeInCells;
    }

    bool ARecastNavMesh::BuildNavigation(const Core::TArray<FBox>& Bounds, Core::FString& Error) {
        Error.clear();
        const auto* World{GetWorld()};

        if (World == nullptr) {
            Error = "The Recast NavMesh is not registered with a world.";

            return false;
        }

        Engine::FDetourNavMeshPtr Mesh{nullptr, dtFreeNavMesh};

        if (!Bounds.empty() && !Engine::FRecastNavMeshGenerator::Build(*World, *this, Bounds, Mesh, Error)) {
            return false;
        }

        if (Mesh == nullptr) {
            mImpl.reset();

            return true;
        }

        auto Impl{std::make_unique<Engine::FPImplRecastNavMesh>(std::move(Mesh), std::max(mAgentRadius.GetBase() * 2.0f, mCellSize.GetBase()), std::max(mMaxStepHeight.GetBase(), mCellHeight.GetBase()))};

        if (!Impl->InitializeQuery()) {
            Error = "Could not initialize the Detour path query.";

            return false;
        }

        mImpl = std::move(Impl);

        return true;
    }

    Engine::FNavigationPath ARecastNavMesh::FindPath(const FVector& Start, const FVector& Goal) const {
        return mImpl != nullptr ? mImpl->FindPath(Start, Goal) : Engine::FNavigationPath{};
    }

    void ARecastNavMesh::DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const {
        if (mImpl != nullptr) {
            mImpl->Draw(DrawInterface);
        }
    }

}
