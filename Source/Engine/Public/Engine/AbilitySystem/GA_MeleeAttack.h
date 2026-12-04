#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"

#include <array>

#include "GA_MeleeAttack.generated.h"

namespace Engine {

    UCLASS()
    class GA_MeleeAttack : public UGameplayAbility {
        GENERATED_BODY()

    public:
        GA_MeleeAttack();
        void SetTrackSlashMinimumDistances(float TrackSlashDistance, float TrackSlash1Distance);
        float PrepareAttack(float DefaultApproachDistance);
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    private:
        float GetTargetDistance() const;
        void OnAttackEnd(const FGameplayEventData&);
        void OnBackstepEnd(const FGameplayEventData&);

        void OnAttackHit(const FGameplayEventData& EventData);

        Core::TArray<CoreUObject::TObjectRef<AActor>> FindMeleeTargets(float Range, float HalfAngleDegrees) const;

    private:
        float mRange = 2.5f;
        float mHalfAngleDegrees = 60.0f;
        Int32 mPreparedAttackIndex = -1;
        float mPreparedMinimumDistance = 0.0f;
        float mPreparedCooldown = 0.0f;
        Int32 mLastAttackIndex = -1;
        std::array<float, 10> mAttackReadyTimes{};
        float mTrackSlashMinimumDistance = 18.0f;
        float mTrackSlash1MinimumDistance = 9.0f;
        float mDamageMultiplier;
    };

}
