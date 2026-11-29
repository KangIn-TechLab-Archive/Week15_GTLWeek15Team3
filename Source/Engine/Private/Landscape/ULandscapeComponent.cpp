#include "Engine/Landscape/ULandscapeComponent.h"

#include "Asset/UStaticMesh.h"
#include "Core/Math/FRay.h"
#include "Core/Math/MathUtility.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/EPrimitiveType.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FLandscapeComponentSceneProxy.h"
#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/UWorld.h"

#include <utility>

namespace Engine {

    Engine::EPrimitiveType ULandscapeComponent::GetPrimitiveType() const {
        return Engine::EPrimitiveType::Count;
    }

    Asset::UStaticMesh* ULandscapeComponent::GetStaticMesh() const {
        return mRenderResources != nullptr ? mRenderResources->GetMesh() : nullptr;
    }

    const Asset::FMeshData& ULandscapeComponent::GetMeshData() const {
        static const Asset::FMeshData Empty{};
        const auto* Mesh{GetStaticMesh()};

        return Mesh != nullptr ? Mesh->GetMeshData() : Empty;
    }

    FBox ULandscapeComponent::GetWorldBounds() const {
        return mRenderResources != nullptr ? mLocalBounds.Transformed(GetWorldMatrix()) : Engine::UPrimitiveComponent::GetWorldBounds();
    }

    bool ULandscapeComponent::Raycast(const FRay& Ray, float& Distance) const {
        FMatrix Inverse{};

        if (mRenderResources == nullptr || !GetWorldBounds().Intersects(Ray, Distance) || !GetWorldMatrix().TryInverse(Inverse)) {
            return false;
        }

        const FRay LocalRay{Inverse.TransformPosition(Ray.mOrigin), Inverse.TransformVector(Ray.mDirection)};

        if (!mLocalBounds.Intersects(LocalRay, Distance)) {
            return false;
        }

        const Uint32 OriginX{static_cast<Uint32>(mHeightmapOrigin.x)};
        const Uint32 OriginY{static_cast<Uint32>(mHeightmapOrigin.y)};
        const Uint32 Side{mQuadsPerSide + 1};
        const Asset::FMeshData& Mesh{GetMeshData()};
        const auto& Indices{Mesh.GetIndices()};
        const auto GetPosition{[&](Uint32 Index) {
            FVector Position{Mesh.GetPositions()[Index]};
            Position.z += mRenderResources->ReadHeight(OriginX + Index % Side, OriginY + Index / Side);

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
        if (!ShouldCreateRenderState()) {
            return {};
        }

        auto Proxy{std::make_unique<Engine::FLandscapeComponentSceneProxy>(mRenderResources, mHeightmapOrigin)};
        InitializeSceneProxy(*Proxy);

        return Proxy;
    }

    bool ULandscapeComponent::ShouldCreateRenderState() const {
        return mRenderResources != nullptr;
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

    Engine::EComponentCreationMethod ULandscapeComponent::GetLegacyCreationMethod() const {
        return Engine::EComponentCreationMethod::Native;
    }

    void ULandscapeComponent::OnRegister() {
        auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(GetOwner())};

        // 타일의 Quad 수를 따로 저장하기 전의 레벨은 메인 Landscape 설정과 저장된 섹션 수에서 복원합니다.
        if (mQuadsPerSide == 0) {
            const Engine::ALandscape* Landscape{Proxy != nullptr ? Proxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(GetOwner())};

            if (Landscape != nullptr) {
                const Uint32 SectionsPerSide{mSections.size() == 4 ? 2u : 1u};
                mQuadsPerSide = static_cast<Uint32>(Landscape->GetQuadsPerSection()) * SectionsPerSide;
            }
        }

        // 레벨에서 복원한 설정으로 런타임 격자와 높이맵을 다시 확보합니다.
        mRenderResources = Engine::FLandscapeRenderResources::Acquire(mQuadsPerSide);

        if (Proxy != nullptr && mRenderResources != nullptr) {
            Proxy->InitializeRegionOrigin(mQuadsPerSide);
        }

        UpdateTile();

        if (auto* Subsystem{GetLandscapeSubsystem()}; Subsystem != nullptr) {
            Subsystem->RegisterLandscapeComponent(*this);
        }
    }

    void ULandscapeComponent::OnUnregister() {
        if (auto* Subsystem{GetLandscapeSubsystem()}; Subsystem != nullptr) {
            Subsystem->UnregisterLandscapeComponent(*this);
        }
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

    void ULandscapeComponent::UpdateTile() {
        if (mRenderResources == nullptr) {
            return;
        }

        mHeightmapOrigin = mRenderResources->GetHeightmapOrigin(static_cast<Uint32>(mTileX), static_cast<Uint32>(mTileY), mQuadsPerSide);
        mLocalBounds = mRenderResources->GetTileBounds(mHeightmapOrigin, mQuadsPerSide);

        UpdateTilePlacement();
        MarkRenderStateDirty();
    }

    void ULandscapeComponent::UpdateTilePlacement() {
        auto* Owner{GetOwner()};

        if (Owner == nullptr || mRenderResources == nullptr) {
            return;
        }

        auto* Root{Owner->GetRootComponent()};
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Owner)};
        const bool IsRelative{Proxy != nullptr && Proxy->mUsesRegionOrigin};
        const Int32 RegionStartX{IsRelative ? Proxy->GetRegionStartX() : 0};
        const Int32 RegionStartY{IsRelative ? Proxy->GetRegionStartY() : 0};

        if (Proxy != nullptr && Root != nullptr && Root != this && GetAttachParent() != Root) {
            SetAttachParent(Root);
        }

        const float TileSize{Engine::LandscapeQuadSize.GetBase() * mQuadsPerSide};
        FTransform Transform{Owner->GetActorTransform()};
        Transform.mLocation = Transform.TransformPosition({TileSize * (mTileX - RegionStartX), TileSize * (mTileY - RegionStartY), 0.0f});
        SetTransform(Transform);
    }

}
