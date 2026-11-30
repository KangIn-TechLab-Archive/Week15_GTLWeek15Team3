#include "Navigation/RecastNavMeshGenerator.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Engine/APawn.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "PhysicsRuntime/FKAggregateGeom.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntime/FPhysXRelease.h"
#include "PhysicsRuntime/PhysicsConversion.h"
#include "PhysicsRuntime/UBodySetup.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace Engine {

    namespace {

        void AppendGeometry(std::span<const FVector> Positions, std::span<const int> Indices, const FVector& Interior, Core::TArray<Engine::FRecastGeometry>& Geometry) {
            Engine::FRecastGeometry Shape{};
            Shape.mVertices.reserve(Positions.size() * 3);
            Shape.mIndices.reserve(Indices.size());
            Shape.mBoundaryPlanes.reserve(Indices.size() / 3);
            const FVector First{Engine::ToRecastPosition(Positions.front())};
            Shape.mBounds = FBox{First, First};

            for (const FVector& Position : Positions) {
                const FVector RecastPosition{Engine::ToRecastPosition(Position)};

                if (!RecastPosition.IsFinite()) {
                    return;
                }

                Shape.mVertices.insert(Shape.mVertices.end(), {RecastPosition.x, RecastPosition.y, RecastPosition.z});
                Shape.mBounds.mMinimum = Shape.mBounds.mMinimum.Min(RecastPosition);
                Shape.mBounds.mMaximum = Shape.mBounds.mMaximum.Max(RecastPosition);
            }

            for (size_t Index{}; Index < Indices.size(); Index += 3) {
                const int FirstIndex{Indices[Index]};
                const int SecondIndex{Indices[Index + 1]};
                const int ThirdIndex{Indices[Index + 2]};
                const FVector& A{Positions[FirstIndex]};
                const FVector& B{Positions[SecondIndex]};
                const FVector& C{Positions[ThirdIndex]};
                FVector Normal{(B - A).Cross(C - A)};

                if (!Normal.Normalize()) {
                    continue;
                }

                const bool IsOutward{Normal.Dot(A - Interior) > 0.0f};
                Shape.mIndices.insert(Shape.mIndices.end(), {FirstIndex, IsOutward ? ThirdIndex : SecondIndex, IsOutward ? SecondIndex : ThirdIndex});
                const FVector PlaneNormal{Engine::ToRecastPosition(IsOutward ? Normal : -Normal)};
                Shape.mBoundaryPlanes.emplace_back(PlaneNormal, -PlaneNormal.Dot(Engine::ToRecastPosition(A)));
            }

            if (!Shape.mIndices.empty()) {
                Geometry.push_back(std::move(Shape));
            }
        }

        void AppendBox(const PhysicsRuntime::FKBoxElem& Element, const FTransform& Transform, Core::TArray<Engine::FRecastGeometry>& Geometry) {
            const PhysicsRuntime::FKBoxElem Box{Element.GetScaled(Transform.mScale)};

            if (!physx::PxBoxGeometry{PhysicsRuntime::ToPxVec3(Box.mHalfExtent)}.isValid()) {
                return;
            }

            Core::TStaticArray<FVector, 8> Positions{};
            const FQuat Rotation{Box.mRotation.Quaternion()};

            for (size_t Index{}; Index < Positions.size(); ++Index) {
                const FVector Extent{(Index & 1) != 0 ? Box.mHalfExtent.x : -Box.mHalfExtent.x, (Index & 2) != 0 ? Box.mHalfExtent.y : -Box.mHalfExtent.y, (Index & 4) != 0 ? Box.mHalfExtent.z : -Box.mHalfExtent.z};
                Positions[Index] = Transform.TransformPositionNoScale(Box.mCenter + Rotation.RotateVector(Extent));
            }

            constexpr int Indices[]{0, 1, 3, 0, 3, 2, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 3, 7, 1, 7, 5};
            AppendGeometry(Positions, Indices, Transform.TransformPositionNoScale(Box.mCenter), Geometry);
        }

        void AppendRoundShape(float Radius, float HalfLength, const FVector& Center, const FQuat& Rotation, const FTransform& Transform, Core::TArray<Engine::FRecastGeometry>& Geometry) {
            if (!std::isfinite(Radius) || !std::isfinite(HalfLength) || Radius <= 0.0f || HalfLength < 0.0f) {
                return;
            }

            constexpr int SliceCount{16};
            constexpr int HemisphereSteps{6};
            constexpr float HalfPi{std::numbers::pi_v<float> * 0.5f};
            constexpr float ElevationStep{HalfPi / HemisphereSteps};
            constexpr float AzimuthStep{std::numbers::pi_v<float> * 2.0f / SliceCount};
            Core::TArray<FVector> Positions{};
            Core::TArray<int> Indices{};
            const auto ToWorld{[&](const FVector& Point) {
                return Transform.TransformPositionNoScale(Center + Rotation.RotateVector(Point));
            }};
            const auto AddRing{[&](float Elevation, float HeightOffset) {
                const float RingRadius{Radius * std::cos(Elevation)};
                const float Height{HeightOffset + Radius * std::sin(Elevation)};

                for (int Slice{}; Slice < SliceCount; ++Slice) {
                    const float Azimuth{AzimuthStep * static_cast<float>(Slice)};
                    Positions.push_back(ToWorld({RingRadius * std::cos(Azimuth), RingRadius * std::sin(Azimuth), Height}));
                }
            }};

            Positions.push_back(ToWorld({0.0f, 0.0f, -HalfLength - Radius}));

            for (int Ring{1}; Ring <= HemisphereSteps; ++Ring) {
                AddRing(-HalfPi + ElevationStep * static_cast<float>(Ring), -HalfLength);
            }

            for (int Ring{HalfLength > 0.0f ? 0 : 1}; Ring < HemisphereSteps; ++Ring) {
                AddRing(ElevationStep * static_cast<float>(Ring), HalfLength);
            }

            const int LastRing{static_cast<int>(Positions.size()) - SliceCount};
            const int TopPole{static_cast<int>(Positions.size())};
            Positions.push_back(ToWorld({0.0f, 0.0f, HalfLength + Radius}));

            for (int Slice{}; Slice < SliceCount; ++Slice) {
                const int NextSlice{(Slice + 1) % SliceCount};
                Indices.insert(Indices.end(), {0, 1 + Slice, 1 + NextSlice, TopPole, LastRing + Slice, LastRing + NextSlice});

                for (int Ring{1}; Ring < LastRing; Ring += SliceCount) {
                    const int A{Ring + Slice};
                    const int B{Ring + NextSlice};
                    Indices.insert(Indices.end(), {A, B, B + SliceCount, A, B + SliceCount, A + SliceCount});
                }
            }

            AppendGeometry(Positions, Indices, Transform.TransformPositionNoScale(Center), Geometry);
        }

        void AppendConvex(const PhysicsRuntime::FKConvexElem& Element, const FTransform& Transform, const PhysicsRuntime::FPhysicsRuntime& Runtime, Core::TArray<Engine::FRecastGeometry>& Geometry) {
            const std::unique_ptr<physx::PxConvexMesh, PhysicsRuntime::FPhysXRelease> Mesh{Runtime.CreateConvexMesh(Element)};
            const physx::PxConvexMeshGeometry Convex{Mesh.get(), physx::PxMeshScale{PhysicsRuntime::ToPxVec3(Transform.mScale)}};

            if (Mesh == nullptr || !Convex.isValid()) {
                return;
            }

            Core::TArray<FVector> Positions{};
            Core::TArray<int> Indices{};
            FVector Interior{};
            Positions.reserve(Mesh->getNbVertices());

            for (physx::PxU32 Index{}; Index < Mesh->getNbVertices(); ++Index) {
                const FVector Position{Transform.TransformPosition(PhysicsRuntime::ToFVector(Mesh->getVertices()[Index]))};
                Positions.push_back(Position);
                Interior += Position;
            }

            for (physx::PxU32 Index{}; Index < Mesh->getNbPolygons(); ++Index) {
                physx::PxHullPolygon Polygon{};

                if (Mesh->getPolygonData(Index, Polygon)) {
                    const auto* Face{Mesh->getIndexBuffer() + Polygon.mIndexBase};

                    for (int Vertex{2}; Vertex < Polygon.mNbVerts; ++Vertex) {
                        Indices.insert(Indices.end(), {Face[0], Face[Vertex - 1], Face[Vertex]});
                    }
                }
            }

            AppendGeometry(Positions, Indices, Interior / static_cast<float>(Positions.size()), Geometry);
        }

    }

    FVector ToRecastPosition(const FVector& Position) {
        return {-Position.x, Position.z, -Position.y};
    }

    FVector FromRecastPosition(const float* Position) {
        return {-Position[0], -Position[2], Position[1]};
    }

    bool CollectRecastGeometry(const Engine::UWorld& World, Core::TArray<Engine::FRecastGeometry>& Geometry, Core::FString& Error) {
        const auto* Level{World.GetPersistentLevel()};
        const auto* Physics{World.GetPhysicsRuntime()};

        if (Level == nullptr) {
            return true;
        }

        for (const auto& Actor : Level->GetActors()) {
            if (Actor == nullptr || Actor->IsPendingDestroy() || Actor->IsA<Engine::APawn>()) {
                continue;
            }

            for (const auto& Component : Actor->GetComponents()) {
                const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(Component.get())};

                if (Primitive == nullptr || !Primitive->IsRegistered() || Primitive->IsSimulatingPhysics()) {
                    continue;
                }

                const auto& Body{Primitive->GetBodyInstance()};

                if (!Body.IsQueryCollisionEnabled() || Body.GetCollisionResponse() != PhysicsRuntime::ECollisionResponse::Block) {
                    continue;
                }

                const auto* Setup{Primitive->GetBodySetup()};

                if (Setup == nullptr) {
                    continue;
                }

                const auto& Shapes{Setup->GetAggGeom()};
                const auto& Transform{Primitive->GetTransform()};

                for (const auto& Element : Shapes.mBoxElems) {
                    AppendBox(Element, Transform, Geometry);
                }

                for (const auto& Element : Shapes.mSphereElems) {
                    const auto Sphere{Element.GetScaled(Transform.mScale)};
                    AppendRoundShape(Sphere.mRadius.GetBase(), 0.0f, Sphere.mCenter, FQuat{}, Transform, Geometry);
                }

                for (const auto& Element : Shapes.mSphylElems) {
                    const auto Capsule{Element.GetScaled(Transform.mScale)};
                    AppendRoundShape(Capsule.mRadius.GetBase(), Capsule.mLength.GetBase() * 0.5f, Capsule.mCenter, Capsule.mRotation.Quaternion(), Transform, Geometry);
                }

                if (Physics == nullptr && !Shapes.mConvexElems.empty()) {
                    Error = "PhysX is required to read the convex collision on " + Actor->GetName() + ".";

                    return false;
                }

                for (const auto& Element : Shapes.mConvexElems) {
                    AppendConvex(Element, Transform, *Physics, Geometry);
                }
            }
        }

        return true;
    }

}
