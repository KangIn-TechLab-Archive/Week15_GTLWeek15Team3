#pragma once

#include "Core/Literals/QuantityTypes.h"
#include "Engine/Navigation/ANavigationData.h"

#include <memory>

#include "ARecastNavMesh.generated.h"

namespace Engine {

    class FPImplRecastNavMesh;

    UCLASS()
    class ARecastNavMesh final : public Engine::ANavigationData {
        GENERATED_BODY()

    public:
        ARecastNavMesh();
        ~ARecastNavMesh() override;

    public:
        Core::FLength GetAgentRadius() const;
        Core::FLength GetAgentHeight() const;
        Core::FLength GetMaxStepHeight() const;
        Core::FAngle GetMaxSlopeAngle() const;

        Core::FLength GetCellSize() const;
        Core::FLength GetCellHeight() const;
        Int32 GetTileSizeInCells() const;

        bool BuildNavigation(const Core::TArray<FBox>& Bounds, Core::FString& Error) override;
        Engine::FNavigationPath FindPath(const FVector& Start, const FVector& Goal) const override;
        void DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const override;

    private:
        UPROPERTY(Edit, Serialize, Category = "Agent")
        Core::FLength mAgentRadius{};

        UPROPERTY(Edit, Serialize, Category = "Agent")
        Core::FLength mAgentHeight{};

        UPROPERTY(Edit, Serialize, Category = "Agent")
        Core::FLength mMaxStepHeight{};

        UPROPERTY(Edit, Serialize, Category = "Agent")
        Core::FAngle mMaxSlopeAngle{};

        UPROPERTY(Edit, Serialize, Category = "Generation")
        Core::FLength mCellSize{};

        UPROPERTY(Edit, Serialize, Category = "Generation")
        Core::FLength mCellHeight{};

        UPROPERTY(Edit, Serialize, Category = "Generation")
        Int32 mTileSizeInCells{};

        std::unique_ptr<Engine::FPImplRecastNavMesh> mImpl{};
    };

}
