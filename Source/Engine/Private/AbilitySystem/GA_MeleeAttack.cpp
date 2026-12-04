#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Core/Log/Log.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GA_Dodge.h"
#include "Engine/AActor.h"
#include "Engine/ACharacter.h"
#include "Engine/Animation/FAnimNode_SequencePlayer.h"
#include "Engine/Animation/UAnimGraphInstance.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "Engine/ULevel.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/GameplayTags.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <random>

namespace Engine {
    DEFINE_LOG_CATEGORY_STATIC(LogMeleeAttack, Log, All);

    namespace {
        FAnimNode_SequencePlayer* FindTurnInPlacePlayer(AActor* Avatar, Int32 Index) {
            constexpr const char* TurnNames[]{"TurnInPlaceLeft90", "TurnInPlaceRight90", "TurnInPlaceLeft180", "TurnInPlaceRight180"};
            ACharacter* Character = CoreUObject::Cast<ACharacter>(Avatar);
            USkeletalMeshComponent* Mesh = Character != nullptr ? Character->GetMesh() : nullptr;
            UAnimGraphInstance* Graph = Mesh != nullptr ? CoreUObject::Cast<UAnimGraphInstance>(Mesh->GetAnimInstance()) : nullptr;
            return Graph != nullptr ? dynamic_cast<FAnimNode_SequencePlayer*>(Graph->FindAssetPlayer(TurnNames[Index])) : nullptr;
        }
    }

    void GA_MeleeAttack::SetTrackSlashMinimumDistances(float TrackSlashDistance, float TrackSlash1Distance) {
        mTrackSlashMinimumDistance = TrackSlashDistance;
        mTrackSlash1MinimumDistance = TrackSlash1Distance;
    }

    void GA_MeleeAttack::SetAttackChainLimits(Int32 MaxAttacks, float MaxSeconds, float RestTime) {
        mMaxChainAttacks = std::max(MaxAttacks, 1);
        mMaxChainSeconds = std::max(MaxSeconds, 0.0f);
        mRestTime = std::max(RestTime, 0.0f);
    }

    float GA_MeleeAttack::GetTargetDistance() const {
        const Engine::AActor* Avatar = GetAvatarActor();
        const Engine::UWorld* World = Avatar != nullptr ? Avatar->GetWorld() : nullptr;
        const Engine::AActor* Target = World != nullptr ? World->GetInputTarget() : nullptr;
        if (Target == nullptr || Target == Avatar) {
            return 0.0f;
        }

        const FVector Offset = Target->GetActorLocation() - Avatar->GetActorLocation();
        return FVector{Offset.x, Offset.y, 0.0f}.Length();
    }

    float GA_MeleeAttack::PrepareAttack(float DefaultApproachDistance, bool InRangeOnly, bool ExcludeLastAttack) {
        enum class ETargetMovement {
            Neutral,
            Approaching,
            Retreating,
            Strafing
        };

        struct FAttackDefinition {
            float ApproachDistance;
            float PreferredDistance;
            float Cooldown;
            ETargetMovement PreferredMovement;
            float MinimumDistance = 0.0f;
        };

        const FAttackDefinition Attacks[] = {
            {4.0f, 3.2f, 4.0f, ETargetMovement::Neutral}, // Swing
            {2.8f, 2.1f, 5.0f, ETargetMovement::Approaching}, // LeftUpwardSlash
            {3.5f, 2.8f, 5.0f, ETargetMovement::Strafing}, // SideSlash
            {4.2f, 3.8f, 7.0f, ETargetMovement::Neutral}, // DownwardSlash
            {1.9f, 1.5f, 5.0f, ETargetMovement::Strafing}, // LeftSpinningSlash
            {27.0f, 25.0f, 15.0f, ETargetMovement::Retreating, mTrackSlashMinimumDistance},
            {1.5f, 0.9f, 7.0f, ETargetMovement::Approaching}, // BackStepSlash
            {12.8f, 11.5f, 11.0f, ETargetMovement::Retreating, mTrackSlash1MinimumDistance},
            {3.9f, 3.4f, 6.0f, ETargetMovement::Strafing}, // RightSpinningSlash
            {2.1f, 1.5f, 4.0f, ETargetMovement::Approaching}, // UpwardSlash
            {8.2f, 7.0f, 9.0f, ETargetMovement::Retreating, 4.5f}, // MultiSlash_Short
        };
        static_assert(std::size(Attacks) == std::tuple_size_v<decltype(mAttackReadyTimes)>);

        if (!InRangeOnly) {
            mPreparedAttackIndex = -1;
        }
        const Engine::AActor* Avatar = GetAvatarActor();
        const Engine::UWorld* World = Avatar != nullptr ? Avatar->GetWorld() : nullptr;
        const Engine::AActor* Target = World != nullptr ? World->GetInputTarget() : nullptr;
        if (Target == nullptr || Target == Avatar) {
            return 0.0f;
        }

        const float Now = World->GetTimeSeconds();
        if (Now < mRestUntil) {
            return 0.0f;
        }

        const FVector Offset = Target->GetActorLocation() - Avatar->GetActorLocation();
        const FVector HorizontalOffset = FVector{Offset.x, Offset.y, 0.0f};
        const float Distance = HorizontalOffset.Length();
        ETargetMovement Movement = ETargetMovement::Neutral;
        const Engine::ACharacter* TargetCharacter = CoreUObject::Cast<Engine::ACharacter>(Target);
        const Engine::UCharacterMovementComponent* TargetMovement = TargetCharacter != nullptr ? TargetCharacter->GetCharacterMovement() : nullptr;
        if (TargetMovement != nullptr && Distance > 0.001f) {
            const FVector Velocity = TargetMovement->GetVelocity();
            const FVector Direction = HorizontalOffset / Distance;
            const float RadialSpeed = Velocity.Dot(Direction);
            const float LateralSpeed = Velocity.Dot(FVector{-Direction.y, Direction.x, 0.0f});
            if (std::abs(LateralSpeed) >= 0.7f && std::abs(LateralSpeed) > std::abs(RadialSpeed)) {
                Movement = ETargetMovement::Strafing;
            } else if (RadialSpeed >= 0.7f) {
                Movement = ETargetMovement::Retreating;
            } else if (RadialSpeed <= -0.7f) {
                Movement = ETargetMovement::Approaching;
            }
        }

        float BestScore = -std::numeric_limits<float>::infinity();
        Int32 BestAttackIndex = -1;
        for (Int32 Index = 0; Index < static_cast<Int32>(std::size(Attacks)); ++Index) {
            const FAttackDefinition& Attack = Attacks[Index];
            if (Now < mAttackReadyTimes[Index] || Distance < Attack.MinimumDistance || Attack.MinimumDistance > Attack.ApproachDistance) {
                continue;
            }
            if ((InRangeOnly && Distance > Attack.ApproachDistance) || (ExcludeLastAttack && Index == mLastAttackIndex)) {
                continue;
            }

            float Score = -std::abs(Distance - Attack.PreferredDistance);
            if (Movement == Attack.PreferredMovement) {
                Score += 1.5f;
            }
            if (Index == mLastAttackIndex) {
                Score -= 1.5f;
            }

            if (Score > BestScore) {
                BestScore = Score;
                BestAttackIndex = Index;
            }
        }

        if (BestAttackIndex < 0) {
            return 0.0f;
        }

        mPreparedAttackIndex = BestAttackIndex;
        const FAttackDefinition& Attack = Attacks[BestAttackIndex];
        mPreparedMinimumDistance = Attack.MinimumDistance;
        mPreparedCooldown = Attack.Cooldown;
        mPreparedApproachDistance = Attack.ApproachDistance > 0.0f ? Attack.ApproachDistance : DefaultApproachDistance;
        return mPreparedApproachDistance;
    }


    GA_MeleeAttack::GA_MeleeAttack() {
        AbilityTags.AddTag(TAG_Character_Ability_Attack_Melee);
        ActivationOwnedTags.AddTag(TAG_Character_State_Attacking);
        ActivationBlockedTags.AddTag(TAG_Character_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_Character_State_Dead);
        ActivationBlockedTags.AddTag(TAG_State_Dead);
        BlockAbilitiesWithTag.AddTag(TAG_Character_Ability_Attack);
    }

    void GA_MeleeAttack::ActivateAbility(const FGameplayEventData*) {
        if (mPreparedAttackIndex < 0) {
            if (PrepareAttack(0.0f) <= 0.0f) {
                CancelAbility();
                return;
            }
        }

        if (GetTargetDistance() < mPreparedMinimumDistance) {
            MACAW_LOG(LogMeleeAttack, Log, "Attack cancelled: index={}, target inside minimum distance={}", mPreparedAttackIndex, mPreparedMinimumDistance);
            mPreparedAttackIndex = -1;
            CancelAbility();
            return;
        }

        if (!CommitAbility()) {
            mPreparedAttackIndex = -1;
            MACAW_LOG(LogMeleeAttack, Warning, "Melee attack commit failed.");
            CancelAbility();
            return;
        }

        ListenForGameplayEvent(TAG_Character_Event_Attack_Hit, &GA_MeleeAttack::OnAttackHit);
        ListenForGameplayEvent(TAG_Character_Event_Attack_End, &GA_MeleeAttack::OnAttackEnd);
        ListenForGameplayEvent(TAG_Character_Event_TurnInPlace_End, &GA_MeleeAttack::OnTurnInPlaceEnd);
        ListenForGameplayEvent(TAG_Character_Event_Backstep_End, &GA_MeleeAttack::OnBackstepEnd);

        mChainAttackCount = 0;
        mUsedComboDodge = false;
        mChainStartTime = GetAvatarActor()->GetWorld()->GetTimeSeconds();
        if (!QueuePreparedAttack()) {
            CancelAbility();
        }
    }

    bool GA_MeleeAttack::QueuePreparedAttack() {
        if (mPreparedAttackIndex < 0) {
            return false;
        }

        SetAnimationStateBool("Attacking", false);
        mAimElapsed = 0.0f;
        mWaitingForAim = true;
        mTriedTurnInPlace = false;
        mTurnInPlaceIndex = -1;
        return true;
    }

    void GA_MeleeAttack::TickAttackFacing(float DeltaTime) {
        if (!mWaitingForAim || DeltaTime <= 0.0f) {
            return;
        }

        Engine::AActor* Avatar = GetAvatarActor();
        const Engine::AActor* Target = Avatar->GetWorld()->GetInputTarget();
        const Engine::UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
        if (Target == nullptr || Target == Avatar || AbilitySystem->HasMatchingGameplayTag(TAG_Character_State_Stunned)
            || AbilitySystem->HasMatchingGameplayTag(TAG_Character_State_Dead) || AbilitySystem->HasMatchingGameplayTag(TAG_State_Dead)) {
            CancelAbility();
            return;
        }

        constexpr float AttackYawRate = 300.0f;
        constexpr float AttackYawTolerance = 8.0f;
        constexpr float MaxAimSeconds = 0.75f;
        FTransform Transform = Avatar->GetActorTransform();
        const FVector Offset = Target->GetActorLocation() - Transform.mLocation;
        const FVector HorizontalOffset = FVector{Offset.x, Offset.y, 0.0f};
        const FRotator Facing = FRotator{Transform.mRotation};
        const float TargetYaw = HorizontalOffset.LengthSquared() > 0.0001f ? HorizontalOffset.Rotation().yaw : Facing.yaw;
        const float YawError = std::remainder(TargetYaw - Facing.yaw, 360.0f);
        if (mTurnInPlaceIndex >= 0) {
            if (std::abs(YawError) <= AttackYawTolerance) {
                if (FAnimNode_SequencePlayer* Player = FindTurnInPlacePlayer(Avatar, mTurnInPlaceIndex)) {
                    Player->SetPaused(true);
                }
                OnTurnInPlaceEnd({});
                return;
            }

            constexpr float TurnNotifyTimeout = 3.0f;
            mAimElapsed += DeltaTime;
            if (mAimElapsed >= TurnNotifyTimeout) {
                MACAW_LOG(LogMeleeAttack, Warning, "TurnInPlace end notify timed out. Cancelling the prepared attack.");
                CancelAbility();
            }
            return;
        }

        if (!mTriedTurnInPlace && std::abs(YawError) >= 45.0f) {
            mTriedTurnInPlace = true;
            const Int32 Direction = YawError < 0.0f ? 0 : 1;
            const Int32 TurnIndex = Direction + (std::abs(YawError) >= 135.0f ? 2 : 0);
            FAnimNode_SequencePlayer* Player = FindTurnInPlacePlayer(Avatar, TurnIndex);
            if (Player != nullptr && SetAnimationStateInt("TurnInPlaceIndex", TurnIndex) && SetAnimationStateBool("TurningInPlace", true)) {
                Player->SetPaused(false);
                mTurnInPlaceIndex = TurnIndex;
                mAimElapsed = 0.0f;
                return;
            }
        }

        const float MaxTurn = AttackYawRate * DeltaTime;
        const float Turn = std::clamp(YawError, -MaxTurn, MaxTurn);
        if (std::abs(Turn) > 0.01f) {
            Transform.mRotation = FQuat{FRotator{Facing.pitch, Facing.yaw + Turn, Facing.roll}};
            Avatar->SetActorTransform(Transform);
        }

        mAimElapsed += DeltaTime;
        if (std::abs(YawError - Turn) > AttackYawTolerance && mAimElapsed < MaxAimSeconds) {
            return;
        }

        const float Distance = HorizontalOffset.Length();
        if (std::abs(YawError - Turn) > AttackYawTolerance || Distance < mPreparedMinimumDistance || Distance > mPreparedApproachDistance) {
            FinishAttackChain();
            return;
        }

        mWaitingForAim = false;
        if (!PlayPreparedAttack()) {
            CancelAbility();
        }
    }

    bool GA_MeleeAttack::PlayPreparedAttack() {
        const Int32 AttackIndex = mPreparedAttackIndex;
        mPreparedAttackIndex = -1;
        const bool IndexSet = SetAnimationStateInt("AttackIndex", AttackIndex);
        if (!IndexSet || !SetAnimationStateBool("Attacking", true)) {
            MACAW_LOG(LogMeleeAttack, Warning, "Melee attack could not set its animation variables: index={}", AttackIndex);
            return false;
        }

        mAttackReadyTimes[AttackIndex] = GetAvatarActor()->GetWorld()->GetTimeSeconds() + mPreparedCooldown;
        mLastAttackIndex = AttackIndex;
        ++mChainAttackCount;
        MACAW_LOG(LogMeleeAttack, Log, "Melee attack requested: serial={}, index={}, chain count={}", GetActivationSerial(), AttackIndex, mChainAttackCount);
        return true;
    }

    void GA_MeleeAttack::OnTurnInPlaceEnd(const FGameplayEventData&) {
        if (mTurnInPlaceIndex >= 0) {
            SetAnimationStateBool("TurningInPlace", false);
            mTurnInPlaceIndex = -1;
            mAimElapsed = 0.0f;
        }
    }

    Core::TArray<CoreUObject::TObjectRef<AActor>> GA_MeleeAttack::FindMeleeTargets(float Range, float HalfAngleDegrees) const {
#if 1
        Core::TArray<CoreUObject::TObjectRef<AActor>> Targets;

        const auto* Actor = GetAvatarActor();
        if (!Actor || !Actor->GetWorld())
        {
            return Targets;
        }

        const FVector Origin = Actor->GetActorLocation();
        const FVector Forward = Actor->GetActorTransform().mRotation.ForwardVector();
        const float MinDot = std::cos(HalfAngleDegrees * std::numbers::pi_v<float> / 180.f);
        for (const auto* Level : Actor->GetWorld()->GetActiveLevels()) {
            if (!Level)
            {
                continue;
            }

            for (const auto& Other : Level->GetActors()) {
                if (Other.get() == Actor || !UAbilitySystemComponent::Find(Other.get()))
                {
                    continue;
                }

                const FVector Delta = Other->GetActorLocation() - Origin;

                const float Distance = Delta.Length();
                if (Distance <= Range && Forward.Dot(Delta) >= MinDot * Distance) {
                    Targets.push_back(CoreUObject::MakeObjectRef(Other.get()));
                }
            }
        }

        return Targets;
#else
        // TODO: Collision 체크로 교체 필요함
#endif
    }

    void GA_MeleeAttack::OnAttackHit(const FGameplayEventData& EventData)
    {
        auto* ASC = GetAbilitySystemComponent();

        const Uint64 Serial = GetActivationSerial();

        const float Power = 10.f;
        for (const auto& Ref : FindMeleeTargets(mRange, mHalfAngleDegrees)) {
            auto* Target = Ref.Get();
            auto* TargetASC = UAbilitySystemComponent::Find(Target);
            if (!TargetASC || !TargetASC->IsPlaying())
            {
                continue;
            }

#if 0
            auto Spec = MakeOutgoingGameplayEffectSpec(GE_Damage::StaticClass());
			// Set the damage amount based on the ability's power and any other relevant factors
            Spec.HitLocation = Target->GetActorLocation();
            Spec.bHasHitLocation = true;

            ASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
#endif
        }

        if (IsActive() && GetActivationSerial() == Serial && ASC->IsPlaying()) {
            // SendGameplayEvent(TAG_Demo_Event_Attack_Resolved, {});
        }
    }

    bool GA_MeleeAttack::HasReachedChainLimit() const {
        const float Now = GetAvatarActor()->GetWorld()->GetTimeSeconds();
        return mChainAttackCount >= mMaxChainAttacks || Now - mChainStartTime >= mMaxChainSeconds;
    }

    bool GA_MeleeAttack::TryComboDodge() {
        constexpr float ComboDodgeChance = 0.20f;
        static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
        std::bernoulli_distribution ShouldDodge{ComboDodgeChance};
        if (mUsedComboDodge || !ShouldDodge(Random)) {
            return false;
        }

        Engine::UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
        const Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Dodge);
        Engine::GA_Dodge* Dodge = Spec != nullptr ? CoreUObject::Cast<Engine::GA_Dodge>(Spec->Instance.get()) : nullptr;
        if (Dodge == nullptr) {
            return false;
        }

        const Engine::FGameplayAbilitySpecHandle DodgeHandle = Spec->Handle;
        if (!Dodge->TryActivateForCombo()) {
            return false;
        }

        mUsedComboDodge = true;
        mPreparedAttackIndex = -1;
        SetAnimationStateBool("Attacking", false);
        mComboDodgeEndedHandle = AbilitySystem->mOnAbilityEnded.Add([this, DodgeHandle](Engine::FGameplayAbilitySpecHandle Handle, bool Cancelled) {
            if (Handle == DodgeHandle) {
                OnComboDodgeEnded(Cancelled);
            }
        });
        return true;
    }

    void GA_MeleeAttack::OnComboDodgeEnded(bool Cancelled) {
        GetAbilitySystemComponent()->mOnAbilityEnded.Remove(mComboDodgeEndedHandle);
        mComboDodgeEndedHandle = 0;
        if (IsActive() && GetAbilitySystemComponent()->IsPlaying()
            && !Cancelled && !HasReachedChainLimit() && PrepareAttack(0.0f, true, true) > 0.0f && QueuePreparedAttack()) {
            return;
        }

        if (IsActive()) {
            FinishAttackChain();
        }
    }

    void GA_MeleeAttack::OnEndAbility(bool) {
        mWaitingForAim = false;
        mTurnInPlaceIndex = -1;
        mPreparedAttackIndex = -1;
        if (mComboDodgeEndedHandle != 0) {
            GetAbilitySystemComponent()->mOnAbilityEnded.Remove(mComboDodgeEndedHandle);
            mComboDodgeEndedHandle = 0;
        }
    }

    void GA_MeleeAttack::OnAttackEnd(const FGameplayEventData&) {
        MACAW_LOG(LogMeleeAttack, Log, "Melee attack end notify received: serial={}", GetActivationSerial());
        const bool ReachedLimit = HasReachedChainLimit();
        if (!ReachedLimit && PrepareAttack(0.0f, true, true) > 0.0f) {
            if (TryComboDodge() || QueuePreparedAttack()) {
                return;
            }
        }

        SetAnimationStateBool("Attacking", false);
        constexpr float BackstepDistance = 1.8f;
        if (ReachedLimit && GetTargetDistance() <= BackstepDistance && SetAnimationStateBool("Backstepping", true)) {
            return;
        }
        FinishAttackChain();
    }

    void GA_MeleeAttack::OnBackstepEnd(const FGameplayEventData&) {
        SetAnimationStateBool("Backstepping", false);
        FinishAttackChain();
    }

    void GA_MeleeAttack::FinishAttackChain() {
        mRestUntil = GetAvatarActor()->GetWorld()->GetTimeSeconds() + mRestTime;
        MACAW_LOG(LogMeleeAttack, Log, "Melee rest started: seconds={}, attacks={}", mRestTime, mChainAttackCount);
        EndAbility();
    }


}
