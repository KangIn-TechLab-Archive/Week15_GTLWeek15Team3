#include "Engine/Navigation/ARecastNavMesh.h"

#include "Core/Literals/UnitLiterals.h"

using namespace Core::Literals;

namespace Engine {

    ARecastNavMesh::ARecastNavMesh()
		: mAgentRadius{0.35_m},
		  mAgentHeight{1.8_m},
		  mMaxStepHeight{0.45_m},
		  mMaxSlopeAngle{45_deg},
		  mCellSize{0.2_m},
		  mCellHeight{0.1_m},
		  mTileSizeInCells{64} {
    }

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

}
