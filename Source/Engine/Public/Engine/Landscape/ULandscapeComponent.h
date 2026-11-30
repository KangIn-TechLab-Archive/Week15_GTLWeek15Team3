#pragma once

#include "Core/Literals/QuantityTypes.h"
#include "Core/Math/FBox.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Landscape/FLandscapeHeightmapRegion.h"
#include "Engine/Landscape/FLandscapeSection.h"
#include "ULandscapeComponent.generated.h"

struct FRay;

namespace Engine {

    inline constexpr Core::FLength LandscapeQuadSize{Core::FLength::FromBase(1.0f)};

    class ULandscapeSubsystem;

    UCLASS()
    class ULandscapeComponent final : public Engine::UPrimitiveComponent {
        GENERATED_BODY()

    public:
        Engine::EPrimitiveType GetPrimitiveType() const override;
        Asset::UStaticMesh* GetStaticMesh() const override;
        const Asset::FMeshData& GetMeshData() const override;
        FBox GetWorldBounds() const override;
        bool Raycast(const FRay& Ray, float& Distance) const;
        std::unique_ptr<Engine::FPrimitiveSceneProxy> CreateSceneProxy() const override;
        bool ShouldCreateRenderState() const override;

        const Engine::FLandscapeHeightmapRegion& GetHeightmapRegion() const;

        Int32 GetTileX() const;
        bool SetTileX(Int32 X);
        Int32 GetTileY() const;
        bool SetTileY(Int32 Y);

        const Core::TArray<Engine::FLandscapeSection>& GetSections() const;
        void SetSections(Core::TArray<Engine::FLandscapeSection> Sections);
        void SetQuadsPerSide(Uint32 Quads);

    private:
        friend class ALandscapeStreamingProxy;

        void OnRegister() override;
        void OnUnregister() override;
        bool SetTileCoordinates(Int32 X, Int32 Y);
        Engine::ULandscapeSubsystem* GetLandscapeSubsystem() const;
        void UpdateTile();
        void UpdateTilePlacement();

    private:
        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetTileX, Setter = SetTileX)
        Int32 mTileX{};

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetTileY, Setter = SetTileY)
        Int32 mTileY{};

        UPROPERTY(Serialize)
        Core::TArray<Engine::FLandscapeSection> mSections{};

        UPROPERTY(Serialize)
        Uint32 mQuadsPerSide{};

        std::shared_ptr<Asset::UStaticMesh> mGrid{};
        Engine::FLandscapeHeightmapRegion mHeightmapRegion{};
        FBox mLocalBounds{};
    };

}
