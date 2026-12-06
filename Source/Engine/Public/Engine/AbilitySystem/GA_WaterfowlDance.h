#pragma once

#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "GA_WaterfowlDance.generated.h"

namespace Engine {

    class UParticleSystemComponent;

    UCLASS()
    class UAnimNotifyState_WaterfowlTrail : public UAnimNotifyState {
        GENERATED_BODY()

    public:
        void NotifyBegin(USkeletalMeshComponent& Mesh, const Core::FString& Name, double Duration) override;
        void NotifyTick(USkeletalMeshComponent& Mesh, const Core::FString& Name, float DeltaSeconds) override;
        void NotifyEnd(USkeletalMeshComponent& Mesh, const Core::FString& Name) override;

    private:
        CoreUObject::TObjectRef<UParticleSystemComponent> mTrail;
    };

    UCLASS()
    class UAnimNotifyState_WaterfowlFinish : public UAnimNotifyState_MeleeHit {
        GENERATED_BODY()

    public:
        void NotifyBegin(USkeletalMeshComponent& Mesh, const Core::FString& Name, double Duration) override;
    };

    UCLASS()
    class GA_WaterfowlDance : public GA_WeaponAttack {
        GENERATED_BODY()

    public:
        GA_WaterfowlDance();
        EAbilityActivationResult CanActivateAbility() const override;
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    private:
        void OnDanceEnd(const FGameplayEventData&);

        float mReadyAt = 0.0f;
    };

}
