#pragma once

#include "Engine/ACharacter.h"

#include <memory>

#include "AEnemyCharacter.generated.h"

namespace Asset {
    class UBehaviorTree;
    class UBTComposite_Sequence;
}

namespace Engine {

    class UBTTask_ActivateAbility;
    class UBTTask_MoveTo;
    class UBTTask_Strafe;

    UCLASS()
    class AEnemyCharacter : public Engine::ACharacter {
        GENERATED_BODY()

    public:
        AEnemyCharacter();
        ~AEnemyCharacter() override;

        bool InitializeDefaultComponents() override;
        void BeginPlay() override;
        bool BlocksCameraCollision() const override { return false; }

    private:
        UPROPERTY(Edit, Serialize, Category = "AI", Name = "InitialApproachDistance")
        float mInitialApproachDistance = 0.0f;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "TrackSlashMinimumDistance")
        float mTrackSlashMinimumDistance = 18.0f;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "TrackSlash1MinimumDistance")
        float mTrackSlash1MinimumDistance = 9.0f;

        std::unique_ptr<Asset::UBehaviorTree> mInitialTree;
        std::unique_ptr<Asset::UBTComposite_Sequence> mInitialSequence;
        std::unique_ptr<Engine::UBTTask_Strafe> mInitialStrafe;
        std::unique_ptr<Engine::UBTTask_MoveTo> mInitialMoveTo;
        std::unique_ptr<Engine::UBTTask_ActivateAbility> mInitialAttack;
    };

}
