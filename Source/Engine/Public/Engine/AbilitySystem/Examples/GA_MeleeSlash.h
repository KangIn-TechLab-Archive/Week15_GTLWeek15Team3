#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_MeleeSlash.generated.h"

namespace Engine {
    UCLASS()
    class GA_MeleeSlash : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_MeleeSlash();
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    private:
        void OnEndAbility(bool bWasCancelled) override;
        void OnAttackWindowChanged(const FGameplayTag&, Int32 Count);
        void RemoveAttackWindow();
        void OnAttackStart(const FGameplayEventData&);
        void OnAttackHit(const FGameplayEventData&);
        void OnAttackEnd(const FGameplayEventData&);
        Core::TArray<CoreUObject::TObjectRef<AActor>> FindMeleeTargets(float Range, float HalfAngleDegrees) const;

        float mRange{1.5f};
        float mHalfAngleDegrees{60.f};
        FActiveGameplayEffectHandle mAttackWindow;
        bool mStarted{};
        bool mHitDone{};
    };
}
