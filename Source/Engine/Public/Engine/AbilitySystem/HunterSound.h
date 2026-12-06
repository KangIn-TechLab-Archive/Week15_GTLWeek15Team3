#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "Engine/Animation/UAnimInstance.h"
#include "HunterSound.generated.h"

namespace Engine {
    // Sound key authored on a Hunter clip. GA_HunterMove dispatches it on the Ability clock.
    UCLASS()
    class UAnimNotify_HunterSound final : public UAnimNotify_PlaySound {
        GENERATED_BODY()

    protected:
        void Play(USkeletalMeshComponent& Mesh, const Core::FString& SoundAsset, float Volume) const override;
    };

    UCLASS()
    class GA_HunterSound final : public UGameplayAbility {
        GENERATED_BODY()

    public:
        GA_HunterSound();
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;
    };

    UCLASS()
    class GC_HunterSound final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()

    public:
        GC_HunterSound();
        void OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const override;
    };

    namespace HunterSound {
        // Plays a clip key through its notify class. Returns false for keys without one.
        bool Dispatch(USkeletalMeshComponent& Mesh, const Asset::FAnimNotifyEvent& Key);
    }
}
