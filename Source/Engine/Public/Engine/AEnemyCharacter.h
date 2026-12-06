#pragma once

#include "Engine/ACharacter.h"
#include "Engine/Animation/UAnimInstance.h"

#include <memory>

#include "AEnemyCharacter.generated.h"

namespace Asset {
    class UBehaviorTree;
    class UBTComposite_Sequence;
    class UBTComposite_Selector;
}

namespace Engine {

    class UAbilitySystemComponent;
    class UPointLightComponent;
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
        void Tick(float DeltaTime) override;
        void ConstrainRootMotionTransform(FTransform& Transform) const override;
        void ApplyRootMotionTransform(const FTransform& Transform) override;
        void OnSkeletalPoseUpdated(const Engine::USkeletalMeshComponent& Mesh) override;
        bool BlocksCameraCollision() const override { return false; }

        /** @brief 현재 플레이의 입력 대상에 대한 전투 트리 시작. 이미 시작한 호출은 성공, 아직 대상이 없으면 재시도 가능 */
        bool StartCombat();
        bool IsPatternTestMode() const { return mPatternTestMode; }
        void SelectNextTestPattern();
        void PlayTestPattern();
        void FlashHiltLight(const FVector& Position);

    private:
        friend class UAnimNotifyState_LockStumble;
        friend class UAnimNotifyState_TrackTarget;
        void PlayHitReaction(Engine::UAbilitySystemComponent& AbilitySystem);
        void UpdateFacingTowardsTarget(float DeltaTime, float YawRate);
        void PlayCombatSoundNotify(const Core::FString& NotifyName);

        // 기존 맵은 BeginPlay에서 자동 시작, 입장 연출이 있는 배치만 외부의 StartCombat 호출까지 대기
        UPROPERTY(Edit, Serialize, Category = "AI", Name = "StartCombatOnBeginPlay")
        bool mStartCombatOnBeginPlay = true;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "PatternTestMode")
        bool mPatternTestMode = false;

        Int32 mTestPattern = 0;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "InitialApproachDistance")
        float mInitialApproachDistance = 0.0f;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "TrackSlashMinimumDistance")
        float mTrackSlashMinimumDistance = 18.0f;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "TrackSlash1MinimumDistance")
        float mTrackSlash1MinimumDistance = 9.0f;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "MaxAttackChainCount")
        Int32 mMaxAttackChainCount = 3;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "MaxAttackChainTime")
        float mMaxAttackChainTime = 7.0f;

        UPROPERTY(Edit, Serialize, Category = "AI", Name = "AttackRestTime")
        float mAttackRestTime = 1.25f;

        float mNextDodgeCheckTime = 0.0f;
        bool mBehaviorPausedForDodge = false;
        bool mDodgeCompleted = false;
        bool mSideDodgeAfterStumble = false;
        bool mDeathStarted = false;
        Int32 mStumbleInterruptedAttacks = 0;
        float mRecentHitTimes[2] = {-2.0f, -2.0f};
        float mQuickCounterReadyAt = 0.0f;
        bool mQuickCounterPending = false;
        bool mBackstepAfterStumble = false;
        bool mCounterAttackAfterStumble = false;
        bool mHitReactionRequested = false;
        bool mHitReactionOwnsStunnedTag = false;
        Int32 mStumbleLockCount = 0;
        Int32 mTrackTargetCount = 0;
        CoreUObject::TObjectRef<Engine::USceneComponent> mWeaponPivot;
        CoreUObject::TObjectRef<Engine::UPointLightComponent> mHiltLight;
        float mHiltLightTimeRemaining = 0.0f;
        CoreUObject::FDelegateHandle mCombatSoundNotifyHandle = 0;
        Index_t mWeaponBoneIndex = InvalidIndex;

        std::unique_ptr<Asset::UBehaviorTree> mInitialTree;
        std::unique_ptr<Asset::UBTComposite_Selector> mCombatSelector;
        std::unique_ptr<Engine::UBTTask_ActivateAbility> mWaterfowlDance;
        std::unique_ptr<Engine::UBTTask_ActivateAbility> mApproach;
        std::unique_ptr<Asset::UBTComposite_Sequence> mInitialSequence;
        std::unique_ptr<Engine::UBTTask_Strafe> mInitialStrafe;
        std::unique_ptr<Engine::UBTTask_MoveTo> mInitialMoveTo;
        std::unique_ptr<Engine::UBTTask_ActivateAbility> mInitialAttack;
    };

    UCLASS()
    class UAnimNotifyState_LockStumble : public UAnimNotifyState {
        GENERATED_BODY()

    public:
        void NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, double Duration) override;
        void NotifyEnd(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name) override;
    };

    UCLASS()
    class UAnimNotifyState_TrackTarget : public UAnimNotifyState {
        GENERATED_BODY()

    public:
        void NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, double Duration) override;
        void NotifyEnd(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name) override;
    };

}
