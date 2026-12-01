#include "Engine/Landscape/ULandscapeComponent.h"

#include "Asset/UStaticMesh.h"
#include "Asset/UTexture2D.h"
#include "Core/Math/FRay.h"
#include "Core/Math/MathUtility.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/EPrimitiveType.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Landscape/FLandscapeComponentSceneProxy.h"
#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/UWorld.h"
#include "PhysicsRuntime/UBodySetup.h"

#include <utility>

namespace Engine {

    Engine::EPrimitiveType ULandscapeComponent::GetPrimitiveType() const {
        return Engine::EPrimitiveType::Count;
    }

    Asset::UStaticMesh* ULandscapeComponent::GetStaticMesh() const {
        return mGrid.get();
    }

    const Asset::FMeshData& ULandscapeComponent::GetMeshData() const {
        static const Asset::FMeshData Empty{};
        const auto* Mesh{GetStaticMesh()};

        return Mesh != nullptr ? Mesh->GetMeshData() : Empty;
    }

    FBox ULandscapeComponent::GetWorldBounds() const {
        return ShouldCreateRenderState() ? mLocalBounds.Transformed(GetWorldMatrix()) : Engine::UPrimitiveComponent::GetWorldBounds();
    }

    bool ULandscapeComponent::Raycast(const FRay& Ray, float& Distance) const {
        FMatrix Inverse{};
        const auto& Region{GetHeightmapRegion()};
        const auto* Texture{Region.mTexture.Get()};

        if (mGrid == nullptr || Texture == nullptr || !GetWorldBounds().Intersects(Ray, Distance) || !GetWorldMatrix().TryInverse(Inverse)) {
            return false;
        }

        const FRay LocalRay{Inverse.TransformPosition(Ray.mOrigin), Inverse.TransformVector(Ray.mDirection)};

        if (!mLocalBounds.Intersects(LocalRay, Distance)) {
            return false;
        }

        const Asset::FMeshData& Mesh{GetMeshData()};
        const auto& Indices{Mesh.GetIndices()};
        const auto GetPosition{[&](Uint32 Index) {
            FVector Position{Mesh.GetPositions()[Index]};
            Position.z += Region.ReadHeight(*Texture, Index % Region.mSamplesPerSide, Index / Region.mSamplesPerSide);

            return Position;
        }};
        bool Found{};
        const auto TestTriangle{[&](const FVector& A, const FVector& B, const FVector& C) {
            float HitDistance{};

            if (Core::Math::IntersectTriangle(LocalRay, A, B, C, HitDistance) && HitDistance < Distance) {
                Distance = HitDistance;
                Found = true;
            }
        }};

        for (Index_t Index{}; Index < Indices.size(); Index += 6) {
            const FVector A{GetPosition(Indices[Index])};
            const FVector C{GetPosition(Indices[Index + 2])};
            TestTriangle(A, GetPosition(Indices[Index + 1]), C);
            TestTriangle(A, C, GetPosition(Indices[Index + 5]));
        }

        return Found;
    }

    std::unique_ptr<Engine::FPrimitiveSceneProxy> ULandscapeComponent::CreateSceneProxy() const {
        const auto* Owner{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};
        const auto& Region{GetHeightmapRegion()};
        auto Texture{Owner != nullptr ? Owner->RetainHeightmap(Region.mTexture) : nullptr};

        if (mGrid == nullptr || Texture == nullptr) {
            return {};
        }

        const FVector2 Origin{static_cast<float>(Region.mOriginX), static_cast<float>(Region.mOriginY)};

        // 루트 Landscape ID와 전역 타일 좌표로 StreamingProxy를 넘어 이웃을 찾습니다.
        const auto* StreamingProxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Owner)};
        const Engine::ALandscape* Landscape{StreamingProxy != nullptr ? StreamingProxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(Owner)};

        // 1×1 섹션에서 LOD 모핑을 적용합니다. 0은 기본 높이 처리 경로를 뜻합니다.
        const Uint32 BaseQuads{mSections.size() == 1u ? mQuadsPerSide : 0u};
        const Engine::FLandscapeTileLocation TileLocation{Landscape != nullptr ? Landscape->GetGuid() : Core::FGuid{}, mTileX, mTileY, BaseQuads};
        auto LodGrids{BaseQuads != 0u ? Engine::AcquireLandscapeGridLods(BaseQuads) : nullptr};
        auto Proxy{std::make_unique<Engine::FLandscapeComponentSceneProxy>(mGrid, std::move(Texture), Origin, Region.mHeightEncoding, std::move(LodGrids), TileLocation, mWeightmapData)};
        InitializeSceneProxy(*Proxy);
        Proxy->mMaterial = mWeightmapData.mMaterial;

        return Proxy;
    }

    bool ULandscapeComponent::ShouldCreateRenderState() const {
        return mGrid != nullptr && mHeightmapRegion.mTexture.IsValid();
    }

    const PhysicsRuntime::UBodySetup* ULandscapeComponent::GetBodySetup() const {
        return mBodySetup.get();
    }

    const Engine::FLandscapeHeightmapRegion& ULandscapeComponent::GetHeightmapRegion() const {
        return mHeightmapRegion;
    }

    const Engine::FLandscapeWeightmapData& ULandscapeComponent::GetWeightmapData() const {
        return mWeightmapData;
    }

    bool ULandscapeComponent::UsesCollisionTessFlag() const {
        const auto* Owner{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};
        return Owner == nullptr || Owner->mSetCollisionTessFlag;
    }

    Int32 ULandscapeComponent::GetTileX() const {
        return mTileX;
    }

    bool ULandscapeComponent::SetTileX(Int32 X) {
        return SetTileCoordinates(X, mTileY);
    }

    Int32 ULandscapeComponent::GetTileY() const {
        return mTileY;
    }

    bool ULandscapeComponent::SetTileY(Int32 Y) {
        return SetTileCoordinates(mTileX, Y);
    }

    const Core::TArray<Engine::FLandscapeSection>& ULandscapeComponent::GetSections() const {
        return mSections;
    }

    void ULandscapeComponent::SetSections(Core::TArray<Engine::FLandscapeSection> Sections) {
        mSections = std::move(Sections);
    }

    void ULandscapeComponent::SetQuadsPerSide(Uint32 Quads) {
        mQuadsPerSide = Quads;
    }

    void ULandscapeComponent::OnRegister() {
        mGrid = Engine::AcquireLandscapeGrid(mQuadsPerSide);
        UpdateTile(false);

        if (auto* Subsystem{GetLandscapeSubsystem()}; Subsystem != nullptr) {
            Subsystem->RegisterLandscapeComponent(*this);
        }
    }

    void ULandscapeComponent::OnUnregister() {
        if (auto* Subsystem{GetLandscapeSubsystem()}; Subsystem != nullptr) {
            Subsystem->UnregisterLandscapeComponent(*this);
        }

        mHeightmapRegion = {};
        mWeightmapData = {};
        mGrid.reset();
    }

    bool ULandscapeComponent::ShouldCreatePhysicsState() const {
        return mHeightmapRegion.mSamplesPerSide >= 2 && mHeightmapRegion.mTexture.IsValid();
    }

    void ULandscapeComponent::OnCreatePhysicsState() {
        const auto& Region{mHeightmapRegion};
        const auto* Texture{Region.mTexture.Get()};
        if (Texture == nullptr) {
            return;
        }

        const Uint32 Side{Region.mSamplesPerSide};
        Core::TArray<std::uint16_t> Samples{};
        Samples.reserve(static_cast<Index_t>(Side) * Side);
        for (Uint32 Y{}; Y < Side; ++Y) {
            for (Uint32 X{}; X < Side; ++X) {
                Samples.push_back(Region.ReadPackedHeight(*Texture, X, Y));
            }
        }

        auto Setup{CoreUObject::NewObject<PhysicsRuntime::UBodySetup>()};
        if (Setup == nullptr) {
            return;
        }

        Setup->SetName(GetName() + "BodySetup");
        Setup->SetHeightField(std::move(Samples), Side, LandscapeQuadSize.GetBase(), Region.mHeightEncoding.mMinimum, Region.mHeightEncoding.mMaximum, UsesCollisionTessFlag());
        mBodySetup = std::move(Setup);
        UPrimitiveComponent::OnCreatePhysicsState();
    }

    void ULandscapeComponent::OnDestroyPhysicsState() {
        UPrimitiveComponent::OnDestroyPhysicsState();
        mBodySetup.reset();
    }

    bool ULandscapeComponent::SetTileCoordinates(Int32 X, Int32 Y) {
        if (X < 0 || Y < 0) {
            return false;
        }

        if (X == mTileX && Y == mTileY) {
            return true;
        }

        auto* Subsystem{GetLandscapeSubsystem()};

        if (Subsystem != nullptr) {
            Subsystem->UnregisterLandscapeComponent(*this);
        }

        mTileX = X;
        mTileY = Y;
        UpdateTile();

        if (Subsystem != nullptr) {
            Subsystem->RegisterLandscapeComponent(*this);
        }

        return true;
    }

    Engine::ULandscapeSubsystem* ULandscapeComponent::GetLandscapeSubsystem() const {
        const auto* World{GetWorld()};

        return World != nullptr ? World->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr;
    }

    void ULandscapeComponent::UpdateTile(bool RefreshPhysics) {
        auto* Owner{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};

        if (mGrid == nullptr || Owner == nullptr) {
            return;
        }

        DestroyPhysicsState();
        const auto PreviousTexture{mHeightmapRegion.mTexture};
        const Uint32 TileX{static_cast<Uint32>(mTileX)};
        const Uint32 TileY{static_cast<Uint32>(mTileY)};
        mHeightmapRegion = Owner->AcquireHeightmapRegion(TileX, TileY, mQuadsPerSide);
        mWeightmapData = Owner->AcquireWeightmap(TileX, TileY, mQuadsPerSide);
        if (PreviousTexture != mHeightmapRegion.mTexture) {
            Owner->ReleaseUnusedHeightmap(PreviousTexture);
        }

        if (const auto* Texture{mHeightmapRegion.mTexture.Get()}; Texture != nullptr) {
            mLocalBounds = mHeightmapRegion.GetBounds(*Texture, mGrid->GetMeshData().GetBounds());
        }

        UpdateTilePlacement();
        MarkRenderStateDirty();
        if (RefreshPhysics) {
            CreatePhysicsState();
        }
    }

    void ULandscapeComponent::UpdateTilePlacement() {
        auto* Owner{GetOwner()};

        if (Owner == nullptr || mGrid == nullptr) {
            return;
        }

        auto* Root{Owner->GetRootComponent()};
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Owner)};
        const Int32 RegionStartX{Proxy != nullptr ? Proxy->GetRegionStartX() : 0};
        const Int32 RegionStartY{Proxy != nullptr ? Proxy->GetRegionStartY() : 0};

        if (Proxy != nullptr && Root != nullptr && Root != this && GetAttachParent() != Root) {
            SetAttachParent(Root);
        }

        const float TileSize{Engine::LandscapeQuadSize.GetBase() * mQuadsPerSide};
        FTransform Transform{Owner->GetActorTransform()};
        Transform.mLocation = Transform.TransformPosition({TileSize * (mTileX - RegionStartX), TileSize * (mTileY - RegionStartY), 0.0f});
        SetTransform(Transform);
    }

}
