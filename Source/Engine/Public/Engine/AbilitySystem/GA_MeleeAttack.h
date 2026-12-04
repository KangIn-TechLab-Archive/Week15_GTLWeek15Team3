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
        void SetAttackChainLimits(Int32 MaxAttacks, float MaxSeconds, float RestTime);
        float PrepareAttack(float DefaultApproachDistance, bool InRangeOnly = false, bool ExcludeLastAttack = false);
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;
        void OnEndAbility(bool Cancelled) override;
        void TickAttackFacing(float DeltaTime);

    private:
        float GetTargetDistance() const;
        bool QueuePreparedAttack();
        bool PlayPreparedAttack();
        bool HasReachedChainLimit() const;
        bool TryComboDodge();
        void OnComboDodgeEnded(bool Cancelled);
        void FinishAttackChain();
        void OnAttackEnd(const FGameplayEventData&);
        void OnTurnInPlaceEnd(const FGameplayEventData&);
        void OnBackstepEnd(const FGameplayEventData&);

        void OnAttackHit(const FGameplayEventData& EventData);

        Core::TArray<CoreUObject::TObjectRef<AActor>> FindMeleeTargets(float Range, float HalfAngleDegrees) const;

    private:
        float mRange = 2.5f;
        float mHalfAngleDegrees = 60.0f;
        Int32 mPreparedAttackIndex = -1;
        float mPreparedMinimumDistance = 0.0f;
        float mPreparedApproachDistance = 0.0f;
        float mPreparedCooldown = 0.0f;
        float mAimElapsed = 0.0f;
        bool mWaitingForAim = false;
        bool mTriedTurnInPlace = false;
        Int32 mTurnInPlaceIndex = -1;
        Int32 mLastAttackIndex = -1;
        std::array<float, 11> mAttackReadyTimes{};
        Int32 mMaxChainAttacks = 3;
        Int32 mChainAttackCount = 0;
        float mMaxChainSeconds = 7.0f;
        float mRestTime = 1.25f;
        float mChainStartTime = 0.0f;
        float mRestUntil = 0.0f;
        CoreUObject::FDelegateHandle mComboDodgeEndedHandle = 0;
        bool mUsedComboDodge = false;
        float mTrackSlashMinimumDistance = 18.0f;
        float mTrackSlash1MinimumDistance = 9.0f;
        float mDamageMultiplier;
    };

}
