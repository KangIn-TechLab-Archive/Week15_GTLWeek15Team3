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
        Uint64 AttackSerial() const { return GetActivationSerial(); }
        Int32 AttackIndex() const { return mLastAttackIndex; }

    private:
        float GetTargetDistance() const;
        void OnAttackEnd(const FGameplayEventData&);
        void OnBackstepEnd(const FGameplayEventData&);

        Int32 mPreparedAttackIndex = -1;
        float mPreparedMinimumDistance = 0.0f;
        float mPreparedCooldown = 0.0f;
        Int32 mLastAttackIndex = -1;
        std::array<float, 10> mAttackReadyTimes{};
        float mTrackSlashMinimumDistance = 18.0f;
        float mTrackSlash1MinimumDistance = 9.0f;
    };

}
