#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Engine/Animation/UAnimInstance.h"

#include <array>
#include <unordered_map>

#include "GA_MeleeAttack.generated.h"

namespace Engine {

    UCLASS(Abstract)
    class GA_WeaponAttack : public UGameplayAbility {
        GENERATED_BODY()

    public:
        void OnEndAbility(bool Cancelled) override;

    protected:
        void ListenForHitWindows(const FGameplayTag& AbilityTag);
        void ClearHitWindows();
        bool TryHitPlayer();
        virtual bool CanProcessHitWindow() const { return true; }

    private:
        void OnHitWindowEvent(const FGameplayEventData& Event);

        FGameplayTag mHitWindowAbilityTag;
        std::unordered_map<Uint64, bool> mHitWindows;
    };

    UCLASS()
    class GA_MeleeAttack : public GA_WeaponAttack {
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
        bool CanProcessHitWindow() const override;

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

    UCLASS()
    class UAnimNotifyState_MeleeHit : public UAnimNotifyState {
        GENERATED_BODY()

    public:
        void NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, double Duration) override;
        void NotifyTick(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, float DeltaTime) override;
        void NotifyEnd(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name) override;

    private:
        void SendHitWindowEvent(Engine::USkeletalMeshComponent& Mesh, const FGameplayTag& EventTag) const;
        FGameplayTag mResolvedAbilityTag;
        Uint64 mHitWindowId = 0;
    };

}
