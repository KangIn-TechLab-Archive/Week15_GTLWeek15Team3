#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "Engine/Animation/UAnimInstance.h"
#include "MaleniaCombatSound.generated.h"

namespace Engine {
    UCLASS()
    class UAnimNotify_MaleniaCombatSound final : public UAnimNotify_PlaySound {
        GENERATED_BODY()

    protected:
        void Play(USkeletalMeshComponent& Mesh, const Core::FString& SoundAsset, float Volume) const override;
    };

    UCLASS()
    class GA_MaleniaCombatSound final : public UGameplayAbility {
        GENERATED_BODY()

    public:
        GA_MaleniaCombatSound();
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;
    };

    UCLASS()
    class GC_MaleniaCombatSound final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()

    public:
        GC_MaleniaCombatSound();
        void OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const override;
    };
}
