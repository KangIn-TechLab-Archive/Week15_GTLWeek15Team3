#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Engine/Animation/UAnimInstance.h"

#include <array>
#include <optional>
#include <unordered_map>

#include "GA_MeleeAttack.generated.h"

namespace Engine {
    bool ApplyWeaponDamage(UAbilitySystemComponent& Source, UAbilitySystemComponent* Target, float DamageRatio);

    class ATestCharacter;

    UCLASS(Abstract)
    class GA_WeaponAttack : public UGameplayAbility {
        GENERATED_BODY()

    public:
        void OnEndAbility(bool Cancelled) override;

    protected:
        void ListenForHitWindows(const FGameplayTag& AbilityTag);
        void ClearHitWindows();
        AActor* FindOverlappingPlayer(const Core::FString& HitComponentName, std::optional<FTransform>* PreviousPose = nullptr, Uint64 HitWindowId = 0) const;
        bool TryHitPlayer(const Core::FString& HitComponentName = {}, float DamageRatio = 1.0f, std::optional<FTransform>* PreviousPose = nullptr, Uint64 HitWindowId = 0);
        virtual bool CanProcessHitWindow() const { return true; }
        virtual bool ShouldSampleWeaponPath() const { return false; }

    private:
        void OnHitWindowEvent(const FGameplayEventData& Event);

        FGameplayTag mHitWindowAbilityTag;
        struct FHitWindow {
            bool Consumed = false;
            std::optional<FTransform> PreviousPose;
        };
        std::unordered_map<Uint64, FHitWindow> mHitWindows;
    };

    UCLASS()
    class GA_MeleeAttack : public GA_WeaponAttack {
        GENERATED_BODY()

    public:
        GA_MeleeAttack();
        void SetTrackSlashMinimumDistances(float TrackSlashDistance, float TrackSlash1Distance);
        void SetAttackChainLimits(Int32 MaxAttacks, float MaxSeconds, float RestTime);
        float PrepareAttack(float DefaultApproachDistance, bool InRangeOnly = false, bool ExcludeLastAttack = false, const std::array<Int32, 3>* ComboCandidates = nullptr, bool IgnoreCooldown = false, float MinimumDistanceOverride = -1.0f);
        bool TryActivateCounterAttack(bool Pursue = false, bool Quick = false);
        static Int32 GetTestPatternCount();
        static const char* GetTestPatternName(Int32 Index);
        bool TryActivateTestPattern(Int32 Index);
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;
        void OnEndAbility(bool Cancelled) override;
        void TickAttackFacing(float DeltaTime);
        void UpdateKickTrail(const USkeletalMeshComponent& Mesh);
        void UpdateHiltSparks(const USkeletalMeshComponent& Mesh);

    private:
        float GetTargetDistance() const;
        bool QueuePreparedAttack();
        bool PlayPreparedAttack();
        bool HasReachedChainLimit() const;
        bool TryComboDodge();
        void OnComboDodgeEnded(bool Cancelled);
        void FinishAttackChain();
        void OnCheckCombo(const FGameplayEventData&);
        void OnAttackEnd(const FGameplayEventData&);
        void OnBladeTrailHitWindow(const FGameplayEventData& Event);
        void StopBladeTrail();
        void StopKickTrail();
        void OnTurnInPlaceEnd(const FGameplayEventData&);
        void OnBackstepEnd(const FGameplayEventData&);

        void OnAttackHit(const FGameplayEventData& EventData);
        void OnGrabEvent(const FGameplayEventData& Event);
        void UpdateGrabbedTarget(float DeltaTime);
        void ReleaseGrabbedTarget(const FVector& Velocity);
        bool CanProcessHitWindow() const override;
        bool ShouldSampleWeaponPath() const override;

        Int32 mPreparedAttackIndex = -1;
        float mPreparedMinimumDistance = 0.0f;
        float mPreparedApproachDistance = 0.0f;
        float mPreparedCooldown = 0.0f;
        float mAimElapsed = 0.0f;
        bool mWaitingForAim = false;
        bool mPlayingTestPattern = false;
        bool mQuickCounter = false;
        bool mKickTrailStarted = false;
        Uint64 mBladeTrailHitWindowId = 0;
        double mHiltSparkTime = -1.0;
        bool mTriedTurnInPlace = false;
        Int32 mTurnInPlaceIndex = -1;
        Int32 mLastAttackIndex = -1;
        std::array<float, 26> mAttackReadyTimes{};
        CoreUObject::TObjectRef<ATestCharacter> mGrabbedTarget;
        float mGrabLiftTime = 0.0f;
        bool mGrabLifting = false;
        bool mGrabImpaled = false;
        Int32 mMaxChainAttacks = 3;
        Int32 mChainAttackCount = 0;
        float mMaxChainSeconds = 7.0f;
        float mRestTime = 1.25f;
        float mChainStartTime = 0.0f;
        float mRestUntil = 0.0f;
        CoreUObject::FDelegateHandle mComboDodgeEndedHandle = 0;
        bool mUsedComboDodge = false;
        bool mComboChecked = false;
        Int32 mDelayedAttackIndex = -1;
        bool mIgnoreOutgoingAttackNotifies = false;
        float mTrackSlashMinimumDistance = 18.0f;
        float mTrackSlash1MinimumDistance = 9.0f;
        float mDamageMultiplier;
    };

    UCLASS()
    class UAnimNotifyState_Grab : public UAnimNotifyState {
        GENERATED_BODY()

    public:
        void NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, double Duration) override;
        void NotifyTick(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, float DeltaTime) override;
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
