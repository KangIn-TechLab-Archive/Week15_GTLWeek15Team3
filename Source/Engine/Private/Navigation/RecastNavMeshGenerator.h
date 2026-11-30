#pragma once

#include "Core/Math/FBox.h"
#include "Core/Math/FVector4.h"
#include "Core/Types.h"

#include <recastnavigation/DetourAlloc.h>
#include <recastnavigation/DetourNavMesh.h>
#include <recastnavigation/Recast.h>

#include <memory>

namespace Engine {

    class ARecastNavMesh;
    class UWorld;

    using FDetourNavMeshPtr = std::unique_ptr<dtNavMesh, decltype(&dtFreeNavMesh)>;
    using FDetourTileDataPtr = std::unique_ptr<unsigned char, decltype(&dtFree)>;

    struct FRecastGeometry {
        FBox mBounds{};
        Core::TArray<float> mVertices{};
        Core::TArray<int> mIndices{};
        Core::TArray<FVector4> mBoundaryPlanes{};
    };

    struct FRecastBuildSettings {
        rcConfig mConfig{};
        float mAgentHeight{};
        float mAgentRadius{};
        float mTileWorldSize{};
    };

    class FRecastTileGenerator {
    public:
        static bool Build(const Engine::FRecastBuildSettings& Settings, const Core::TArray<FBox>& Bounds, const Core::TArray<Engine::FRecastGeometry>& Geometry, int TileX, int TileY, dtNavMesh& NavMesh, Core::FString& Error);
    };

    class FRecastNavMeshGenerator {
    public:
        static bool Build(const Engine::UWorld& World, const Engine::ARecastNavMesh& NavData, const Core::TArray<FBox>& Bounds, Engine::FDetourNavMeshPtr& OutMesh, Core::FString& Error);
    };

    FVector ToRecastPosition(const FVector& Position);
    FVector FromRecastPosition(const float* Position);
    bool CollectRecastGeometry(const Engine::UWorld& World, Core::TArray<Engine::FRecastGeometry>& Geometry, Core::FString& Error);

}
