#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Core/Log/Log.h"
#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GA_Dodge.h"
#include "Engine/AActor.h"
#include "Engine/ACharacter.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/ATestCharacter.h"
#include "Engine/Animation/FAnimNode_SequencePlayer.h"
#include "Engine/Animation/UAnimGraphInstance.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Component/UBoxComponent.h"
#include "Engine/Component/USphereComponent.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "PhysicsRuntime/FBodyInstance.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/GameplayTags.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <iterator>
#include <limits>
#include <random>
#include <string_view>

namespace Engine {
    DEFINE_LOG_CATEGORY_STATIC(LogMeleeAttack, Log, All);

    namespace {
        constexpr float AttackYawTolerance = 8.0f;
        constexpr Int32 JumpDownwardSlashEnter = 12;
        constexpr Int32 JumpDownwardSlashExit = 13;
        constexpr Int32 TrackKick = 14;
        constexpr Int32 GrabEnter = 15;
        constexpr Int32 GrabExit = 16;
        constexpr Int32 LongTrackKick = 17;

        // Indexed by AttackIndex. Each row matches the direct transitions in AG_Malenia.
        constexpr std::array<Int32, 3> ComboTargets[] = {
            {2, 3, 8}, {0, 3, 9}, {0, 4, 8}, {0, 1, 2}, {2, 6, 9}, {0, 2, 7},
            {1, 4, 9}, {0, 3, 10}, {0, 2, 3}, {0, 1, 4}, {0, 2, 3}, {0, 3, 10}, {JumpDownwardSlashExit, -1, -1}, {-1, -1, -1}, {0, 3, 10}, {-1, -1, -1}, {-1, -1, -1},
            {2, 10, 19}, {19, 20, 6}, {20, 18, 9}, {21, 2, 9}, {11, 17, 22}, {19, 2, 24}, {19, 21, 25}, {5, 17, 22}, {11, 23, 18}
        };
        constexpr const char* AttackPlayerNames[] = {
            "Attack_Swing", "LeftUpwardSlash", "SideSlash", "DownwardSlash", "LeftSpinningSlash",
            "TrackSlash_2", "BackStepSlash", "TrackSlash_1", "RightSpinningSlash", "UpwardSlash", "MultiSlash_Short", "Pierce",
            "JumpDownwardSlash_Enter", "JumpDownwardSlash_Exit", "TrackKick", "Grab_Enter", "Grab_Extit",
            "LongTrackKick", "Slash_1", "Slash_2", "Slash_3", "SlashBackstep",
            "MultiSlash_Long", "MultiSlash_Fast", "SlashBackstep_1", "SlashBackstep_2"
        };
        static_assert(std::size(ComboTargets) == std::size(AttackPlayerNames));
        constexpr Int32 TestAttackIndices[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, JumpDownwardSlashEnter, TrackKick, GrabEnter, LongTrackKick, 18, 19, 20, 21, 22, 23, 24, 25};

        UParticleSystemComponent* FindParticleSystemComponent(const AActor& Actor, const char* Name) {
            for (const std::unique_ptr<UActorComponent>& Component : Actor.GetComponents()) {
                if (Component->GetName() == Name) {
                    return CoreUObject::Cast<UParticleSystemComponent>(Component.get());
                }
            }

            return nullptr;
        }

        constexpr Int32 BleedPerHit = 10;
        constexpr float BleedDamageRatio = .40f;

        // A threshold contact spends the buildup even if a defense absorbs it.
        bool ConsumeBleedThreshold(UAbilitySystemComponent& Target) {
            const auto Handle=Target.FindAggregatedEffect(GE_CharacterBase_Bleed::StaticClass());
            const auto Stacks=Target.GetActiveEffectStackCount(Handle);
            if (Stacks<=0) return false;
            const auto Def=Target.MakeOutgoingSpec(GE_CharacterBase_Bleed::StaticClass()).Def;
            return Def && Stacks+BleedPerHit>=Def->StackLimitCount && Target.RemoveActiveGameplayEffect(Handle);
        }
    }

    bool ApplyWeaponDamage(UAbilitySystemComponent& Source, UAbilitySystemComponent* Target, float DamageRatio) {
        if (Target == nullptr || !Target->IsPlaying()) {
            return false;
        }

        const FGameplayAttribute HealthAttribute = UCharacterBaseAttributeSet::GetHealthAttribute();
        const float HealthBefore = Target->GetNumericAttribute(HealthAttribute);
        const float Damage = Source.GetNumericAttribute(UCharacterBaseAttributeSet::GetPowerAttribute()) * DamageRatio;
        if (HealthBefore <= 0.0f || Damage <= 0.0f) {
            return false;
        }

        const AActor* Attacker = Source.GetAvatarActor();
        const bool IsMalenia = Attacker != nullptr && Attacker->GetName() == "Malenia";
        const CoreUObject::TObjectRef<UAbilitySystemComponent> SourceRef = CoreUObject::MakeObjectRef(&Source);
        const CoreUObject::TObjectRef<UAbilitySystemComponent> TargetRef = CoreUObject::MakeObjectRef(Target);

        const bool Burst=IsMalenia && ConsumeBleedThreshold(*Target);
        if (!SourceRef || !TargetRef || !Target->IsPlaying()) return Burst;
        const float Bonus=Burst ? Target->GetNumericAttribute(UCharacterBaseAttributeSet::GetMaxHealthAttribute())*BleedDamageRatio : 0.f;
        FGameplayEffectSpec DamageSpec = Source.MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
        DamageSpec.SetSetByCallerMagnitude(TAG_Data_Damage, Damage+Bonus);
        bool Applied = false;
        Source.ApplyGameplayEffectSpecToTarget(DamageSpec, Target, &Applied);

        UAbilitySystemComponent* HealingSource = SourceRef.Get();
        const UAbilitySystemComponent* DamagedTarget = TargetRef.Get();
        if (Applied && IsMalenia && DamagedTarget != nullptr && HealingSource != nullptr && HealingSource->IsPlaying()
            && !HealingSource->HasMatchingGameplayTag(TAG_State_Dead) && !HealingSource->HasMatchingGameplayTag(TAG_Character_State_Dead)
            && HealingSource->GetNumericAttribute(HealthAttribute) > 0.0f) {
            constexpr float LifestealRatio = 0.25f;
            const float DamageDealt = HealthBefore - DamagedTarget->GetNumericAttribute(HealthAttribute);
            if (DamageDealt > 0.0f) {
                FGameplayCueParameters Sound;
                Sound.Variant = 61070276;
                HealingSource->ExecuteGameplayCue(TAG_GameplayCue_Malenia_CombatSound, Sound);

                FGameplayEffectSpec HealingSpec = HealingSource->MakeOutgoingSpec(GE_CharacterBase_IncreaseHealth::StaticClass());
                HealingSpec.SetSetByCallerMagnitude(TAG_Data_Healing, std::min(Damage,DamageDealt) * LifestealRatio);
                HealingSource->ApplyGameplayEffectSpecToSelf(HealingSpec);
                UAbilitySystemComponent* BleedSource = SourceRef.Get();
                UAbilitySystemComponent* BleedTarget = TargetRef.Get();
                if (!Burst && BleedSource != nullptr && BleedTarget != nullptr && BleedTarget->GetNumericAttribute(HealthAttribute) > 0.0f) {
                    auto Buildup=BleedSource->MakeOutgoingSpec(GE_CharacterBase_Bleed::StaticClass());
                    Buildup.StackCount=BleedPerHit;
                    BleedSource->ApplyGameplayEffectSpecToTarget(Buildup,BleedTarget);
                }
            }
        }
        // Never retry a spent burst later in the same hit window.
        return Applied || Burst;
    }

    namespace {
        FAnimNode_SequencePlayer* FindAttackPlayer(AActor* Avatar, Int32 Index) {
            ACharacter* Character = CoreUObject::Cast<ACharacter>(Avatar);
            USkeletalMeshComponent* Mesh = Character != nullptr ? Character->GetMesh() : nullptr;
            UAnimGraphInstance* Graph = Mesh != nullptr ? CoreUObject::Cast<UAnimGraphInstance>(Mesh->GetAnimInstance()) : nullptr;
            return Graph != nullptr ? dynamic_cast<FAnimNode_SequencePlayer*>(Graph->FindAssetPlayer(AttackPlayerNames[Index])) : nullptr;
        }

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

    float GA_MeleeAttack::PrepareAttack(float DefaultApproachDistance, bool InRangeOnly, bool ExcludeLastAttack, const std::array<Int32, 3>* ComboCandidates, bool IgnoreCooldown, float MinimumDistanceOverride) {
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
            float MinimumDistance;
            float SelectionWeight;
        };

        const FAttackDefinition Attacks[] = {
            {4.0f, 3.2f, 4.0f, ETargetMovement::Neutral, 0.0f, 3.0f}, // Swing
            {2.8f, 2.1f, 5.0f, ETargetMovement::Approaching, 0.0f, 2.5f}, // LeftUpwardSlash
            {3.5f, 2.8f, 5.0f, ETargetMovement::Strafing, 0.0f, 3.0f}, // SideSlash
            {4.2f, 3.8f, 7.0f, ETargetMovement::Neutral, 0.0f, 0.8f}, // DownwardSlash
            {1.9f, 1.5f, 5.0f, ETargetMovement::Strafing, 0.0f, 1.7f}, // LeftSpinningSlash
            {27.0f, 25.0f, 15.0f, ETargetMovement::Retreating, mTrackSlashMinimumDistance, 0.35f},
            {1.5f, 0.9f, 7.0f, ETargetMovement::Approaching, 0.0f, 1.4f}, // BackStepSlash
            {12.8f, 11.5f, 11.0f, ETargetMovement::Retreating, mTrackSlash1MinimumDistance, 0.5f},
            {3.9f, 3.4f, 6.0f, ETargetMovement::Strafing, 0.0f, 1.5f}, // RightSpinningSlash
            {2.1f, 1.5f, 4.0f, ETargetMovement::Approaching, 0.0f, 3.0f}, // UpwardSlash
            {8.2f, 7.0f, 9.0f, ETargetMovement::Retreating, 4.5f, 0.65f}, // MultiSlash_Short
            {13.0f, 10.0f, 12.0f, ETargetMovement::Retreating, 3.0f, 0.4f}, // Pierce
            {6.0f, 4.5f, 10.0f, ETargetMovement::Neutral, 0.0f, 0.6f}, // JumpDownwardSlash_Enter
            {3.5f, 2.0f, 0.0f, ETargetMovement::Neutral, 0.0f, 1.0f}, // JumpDownwardSlash_Exit
            {5.0f, 3.5f, 7.0f, ETargetMovement::Retreating, 0.0f, 1.25f}, // TrackKick
            {8.5f, 6.0f, 15.0f, ETargetMovement::Retreating, 2.0f, 0.3f}, // GrabEnter
            {0.0f, 0.0f, 0.0f, ETargetMovement::Neutral, 0.0f, 1.0f}, // GrabExit
            {9.1f, 7.4f, 10.0f, ETargetMovement::Retreating, 3.0f, 0.55f}, // LongTrackKick
            {4.3f, 3.4f, 5.0f, ETargetMovement::Neutral, 0.0f, 3.0f}, // Slash_1
            {2.9f, 2.1f, 5.0f, ETargetMovement::Approaching, 0.0f, 3.5f}, // Slash_2
            {4.4f, 3.5f, 8.0f, ETargetMovement::Neutral, 0.0f, 0.65f}, // Slash_3
            {2.4f, 1.4f, 8.0f, ETargetMovement::Approaching, 0.0f, 1.8f}, // SlashBackstep
            {14.6f, 12.1f, 13.0f, ETargetMovement::Retreating, 5.0f, 0.45f}, // MultiSlash_Long
            {15.2f, 12.8f, 14.0f, ETargetMovement::Retreating, 5.5f, 0.55f}, // MultiSlash_Fast
            {3.0f, 2.2f, 8.0f, ETargetMovement::Approaching, 0.0f, 1.5f}, // SlashBackstep_1
            {3.2f, 2.5f, 9.0f, ETargetMovement::Strafing, 0.0f, 1.3f}, // SlashBackstep_2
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
        if (!IgnoreCooldown && Now < mRestUntil) {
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
        std::array<double, std::size(Attacks)> AttackWeights{};
        double TotalWeight = 0.0;
        const bool UseAttackWeights = ComboCandidates == nullptr && !IgnoreCooldown;
        const bool IsMalenia = Avatar->GetName() == "Malenia";
        for (Int32 Index = 0; Index < static_cast<Int32>(std::size(Attacks)); ++Index) {
            if ((ComboCandidates == nullptr && (Index == JumpDownwardSlashExit || Index == GrabExit))
                || (ComboCandidates != nullptr && std::ranges::find(*ComboCandidates, Index) == ComboCandidates->end())) {
                continue;
            }
            const FAttackDefinition& Attack = Attacks[Index];
            const float MinimumDistance = MinimumDistanceOverride >= 0.0f ? MinimumDistanceOverride : Attack.MinimumDistance;
            if ((!IgnoreCooldown && Now < mAttackReadyTimes[Index]) || Distance < MinimumDistance || MinimumDistance > Attack.ApproachDistance) {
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

            if (UseAttackWeights && Distance <= Attack.ApproachDistance) {
                const double Weight = IsMalenia
                    ? std::sqrt(Attack.SelectionWeight) * std::exp(0.20 * Score)
                    : Attack.SelectionWeight * std::exp(0.50 * Score);
                AttackWeights[Index] = Weight;
                TotalWeight += Weight;
            }

            if (Score > BestScore) {
                BestScore = Score;
                BestAttackIndex = Index;
            }
        }

        if (BestAttackIndex < 0) {
            return 0.0f;
        }

        if (TotalWeight > 0.0) {
            static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
            std::discrete_distribution<Int32> SelectAttack(AttackWeights.begin(), AttackWeights.end());
            BestAttackIndex = SelectAttack(Random);
        }

        mPreparedAttackIndex = BestAttackIndex;
        const FAttackDefinition& Attack = Attacks[BestAttackIndex];
        mPreparedMinimumDistance = MinimumDistanceOverride >= 0.0f ? MinimumDistanceOverride : Attack.MinimumDistance;
        mPreparedCooldown = Attack.Cooldown * (IsMalenia ? 0.45f : 1.0f);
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

    bool GA_MeleeAttack::TryActivateCounterAttack(bool Pursue, bool Quick) {
        if (IsActive()) {
            return false;
        }

        mPreparedAttackIndex = -1;
        constexpr std::array<Int32, 3> PursuitAttacks = {7, -1, -1}; // TrackSlash_1
        constexpr std::array<Int32, 3> QuickCounterAttacks = {19, -1, -1}; // Slash_2
        const std::array<Int32, 3>* Candidates = Quick ? &QuickCounterAttacks : Pursue ? &PursuitAttacks : nullptr;
        if (PrepareAttack(0.0f, true, false, Candidates, true, Pursue ? 2.0f : -1.0f) <= 0.0f) {
            return false;
        }

        mQuickCounter = Quick;
        if (GetAbilitySystemComponent()->TryActivateAbility(GetSpecHandle()) == EAbilityActivationResult::Success && IsActive()) {
            return true;
        }

        mQuickCounter = false;
        mPreparedAttackIndex = -1;
        return false;
    }

    Int32 GA_MeleeAttack::GetTestPatternCount() {
        return static_cast<Int32>(std::size(TestAttackIndices));
    }

    const char* GA_MeleeAttack::GetTestPatternName(Int32 Index) {
        return AttackPlayerNames[TestAttackIndices[Index]];
    }

    bool GA_MeleeAttack::TryActivateTestPattern(Int32 Index) {
        if (IsActive() || Index < 0 || Index >= GetTestPatternCount()) {
            return false;
        }

        mPreparedAttackIndex = TestAttackIndices[Index];
        mPreparedCooldown = 0.0f;
        mPlayingTestPattern = true;
        if (GetAbilitySystemComponent()->TryActivateAbility(GetSpecHandle()) == EAbilityActivationResult::Success && IsActive()) {
            return true;
        }

        mPreparedAttackIndex = -1;
        mPlayingTestPattern = false;
        return false;
    }

    void GA_MeleeAttack::ActivateAbility(const FGameplayEventData*) {
        if (mPreparedAttackIndex < 0) {
            if (PrepareAttack(0.0f) <= 0.0f) {
                CancelAbility();
                return;
            }
        }

        if (!mPlayingTestPattern) {
            const float Distance = GetTargetDistance();
            if ((Distance < mPreparedMinimumDistance || Distance > mPreparedApproachDistance) && (mQuickCounter || PrepareAttack(0.0f, true) <= 0.0f)) {
                MACAW_LOG(LogMeleeAttack, Log, "Attack cancelled: no attack in range at distance={}", Distance);
                mPreparedAttackIndex = -1;
                CancelAbility();
                return;
            }
        }

        if (!CommitAbility()) {
            mPreparedAttackIndex = -1;
            MACAW_LOG(LogMeleeAttack, Warning, "Melee attack commit failed.");
            CancelAbility();
            return;
        }

        if (GetAvatarActor()->GetName() == "Malenia") {
            ListenForGameplayEvent(TAG_Character_Event_Attack_HitWindow_Begin, &GA_MeleeAttack::OnBladeTrailHitWindow);
            ListenForGameplayEvent(TAG_Character_Event_Attack_HitWindow_Tick, &GA_MeleeAttack::OnBladeTrailHitWindow);
            ListenForGameplayEvent(TAG_Character_Event_Attack_HitWindow_End, &GA_MeleeAttack::OnBladeTrailHitWindow);
        }
        ListenForHitWindows(TAG_Character_Ability_Attack_Melee);
        ListenForGameplayEvent(TAG_Character_Event_Attack_Hit, &GA_MeleeAttack::OnAttackHit);
        ListenForGameplayEvent(TAG_Character_Event_Attack_End, &GA_MeleeAttack::OnAttackEnd);
        ListenForGameplayEvent(TAG_Character_Event_Attack_CheckCombo, &GA_MeleeAttack::OnCheckCombo);
        ListenForGameplayEvent(TAG_Character_Event_Grab_Check, &GA_MeleeAttack::OnGrabEvent);
        ListenForGameplayEvent(TAG_Character_Event_Grab_Lift, &GA_MeleeAttack::OnGrabEvent);
        ListenForGameplayEvent(TAG_Character_Event_Grab_Impact, &GA_MeleeAttack::OnGrabEvent);
        ListenForGameplayEvent(TAG_Character_Event_Grab_Release, &GA_MeleeAttack::OnGrabEvent);
        ListenForGameplayEvent(TAG_Character_Event_TurnInPlace_End, &GA_MeleeAttack::OnTurnInPlaceEnd);
        ListenForGameplayEvent(TAG_Character_Event_Backstep_End, &GA_MeleeAttack::OnBackstepEnd);

        mChainAttackCount = 0;
        mUsedComboDodge = false;
        mComboChecked = false;
        mIgnoreOutgoingAttackNotifies = false;
        mChainStartTime = GetAvatarActor()->GetWorld()->GetTimeSeconds();
        if (!(mPlayingTestPattern ? PlayPreparedAttack() : QueuePreparedAttack())) {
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
        mIgnoreOutgoingAttackNotifies = false;
        if (mLastAttackIndex == GrabExit) {
            UpdateGrabbedTarget(DeltaTime);
        }
        if (mDelayedAttackIndex >= 0) {
            FAnimNode_SequencePlayer* Player = FindAttackPlayer(GetAvatarActor(), mDelayedAttackIndex);
            constexpr double DelayedWindupSeconds = 0.22;
            if (Player == nullptr || Player->GetAccumulatedTime() >= DelayedWindupSeconds) {
                if (Player != nullptr) {
                    Player->mPlayRate = 1.0f;
                }
                mDelayedAttackIndex = -1;
            }
        }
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

        constexpr float AttackYawRate = 360.0f;
        constexpr float MaxAimSeconds = 0.75f;
        FTransform Transform = Avatar->GetActorTransform();
        const FVector Offset = Target->GetActorLocation() - Transform.mLocation;
        const FVector HorizontalOffset = FVector{Offset.x, Offset.y, 0.0f};
        const FRotator Facing = FRotator{Transform.mRotation};
        const float TargetYaw = HorizontalOffset.LengthSquared() > 0.0001f ? HorizontalOffset.Rotation().yaw : Facing.yaw;
        const float YawError = std::remainder(TargetYaw - Facing.yaw, 360.0f);
        const float Distance = HorizontalOffset.Length();
        constexpr float NearTurnDistance = 2.0f;
        constexpr float FarTurnDistance = 8.0f;
        constexpr float NearTurnPlayRate = 1.75f;
        const float NearWeight = std::clamp((FarTurnDistance - Distance) / (FarTurnDistance - NearTurnDistance), 0.0f, 1.0f);
        const float TurnPlayRate = std::lerp(1.0f, NearTurnPlayRate, NearWeight);

        if (mTurnInPlaceIndex >= 0) {
            const bool Aligned = std::abs(YawError) <= AttackYawTolerance;
            if (FAnimNode_SequencePlayer* Player = FindTurnInPlacePlayer(Avatar, mTurnInPlaceIndex)) {
                Player->mPlayRate = TurnPlayRate;
                Player->SetPaused(Aligned);
            }
            if (Aligned) {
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
                Player->mPlayRate = TurnPlayRate;
                Player->SetPaused(false);
                mTurnInPlaceIndex = TurnIndex;
                mAimElapsed = 0.0f;
                return;
            }
        }

        const float MaxTurn = AttackYawRate * TurnPlayRate * DeltaTime;
        const float Turn = std::clamp(YawError, -MaxTurn, MaxTurn);
        if (std::abs(Turn) > 0.01f) {
            Transform.mRotation = FQuat{FRotator{Facing.pitch, Facing.yaw + Turn, Facing.roll}};
            Avatar->SetActorTransform(Transform);
        }

        mAimElapsed += DeltaTime;
        if (std::abs(YawError - Turn) > AttackYawTolerance && mAimElapsed < MaxAimSeconds) {
            return;
        }

        if (std::abs(YawError - Turn) > AttackYawTolerance) {
            FinishAttackChain();
            return;
        }

        if ((Distance < mPreparedMinimumDistance || Distance > mPreparedApproachDistance)
            && (mQuickCounter || PrepareAttack(0.0f, true, mChainAttackCount > 0) <= 0.0f)) {
            FinishAttackChain();
            return;
        }

        mWaitingForAim = false;
        if (!PlayPreparedAttack()) {
            CancelAbility();
        }
    }

    bool GA_MeleeAttack::PlayPreparedAttack() {
        StopBladeTrail();
        StopKickTrail();
        mHiltSparkTime = -1.0;
        const Int32 AttackIndex = mPreparedAttackIndex;
        mPreparedAttackIndex = -1;
        const bool IndexSet = SetAnimationStateInt("AttackIndex", AttackIndex);
        if (!IndexSet || !SetAnimationStateBool("Attacking", true)) {
            MACAW_LOG(LogMeleeAttack, Warning, "Melee attack could not set its animation variables: index={}", AttackIndex);
            return false;
        }

        if (FAnimNode_SequencePlayer* Player = FindAttackPlayer(GetAvatarActor(), AttackIndex)) {
            const std::string_view AttackName = AttackPlayerNames[AttackIndex];
            const bool IsLightAttack = AttackName == "Attack_Swing" || AttackName == "SideSlash" || AttackName == "UpwardSlash"
                || AttackName == "Slash_1" || AttackName == "Slash_2";
            Player->mPlayRate = IsLightAttack ? 1.10f : 1.0f;
            Player->SetPaused(false);

            if (GetAvatarActor()->GetName() == "Malenia") {
                struct FHiltSparkCue {
                    std::string_view Attack;
                    Int32 Frame;
                };
                // Macaw의 30 fps 클립에서 의수와 검이 공격 자세로 바뀌는 지점입니다.
                constexpr FHiltSparkCue HiltSparkCues[] = {
                    {"TrackSlash_2", 54},
                    {"MultiSlash_Short", 4},
                    {"Pierce", 14},
                    {"JumpDownwardSlash_Enter", 35},
                    {"MultiSlash_Long", 8},
                    {"MultiSlash_Fast", 8}
                };
                for (const FHiltSparkCue& Cue : HiltSparkCues) {
                    if (Cue.Attack == AttackName) {
                        mHiltSparkTime = Cue.Frame / 30.0;
                        break;
                    }
                }
            }
        }
        mDelayedAttackIndex = -1;
        mComboChecked = mQuickCounter || AttackIndex == GrabEnter || AttackIndex == GrabExit;
        mAttackReadyTimes[AttackIndex] = GetAvatarActor()->GetWorld()->GetTimeSeconds() + mPreparedCooldown;
        mLastAttackIndex = AttackIndex;
        ++mChainAttackCount;
        MACAW_LOG(LogMeleeAttack, Log, "Melee attack requested: serial={}, index={}, attack={}, chain count={}", GetActivationSerial(), AttackIndex, AttackPlayerNames[AttackIndex], mChainAttackCount);
        return true;
    }

    void GA_MeleeAttack::OnTurnInPlaceEnd(const FGameplayEventData&) {
        if (mTurnInPlaceIndex >= 0) {
            SetAnimationStateBool("TurningInPlace", false);
            mTurnInPlaceIndex = -1;
            mAimElapsed = 0.0f;
        }
    }

    void UAnimNotifyState_Grab::NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, double) {
        NotifyTick(Mesh, Name, 0.0f);
    }

    void UAnimNotifyState_Grab::NotifyTick(Engine::USkeletalMeshComponent& Mesh, const Core::FString&, float) {
        FGameplayEventData Event;
        Event.HitComponentName = mHitComponentName;
        SendGameplayEventToActor(Mesh.GetOwner(), TAG_Character_Event_Grab_Check, std::move(Event));
    }

    void GA_MeleeAttack::OnGrabEvent(const FGameplayEventData& Event) {
        AActor* Avatar = GetAvatarActor();
        if (Event.EventTag == TAG_Character_Event_Grab_Check) {
            if (mLastAttackIndex != GrabEnter || !CanProcessHitWindow()) {
                return;
            }

            ATestCharacter* Target = CoreUObject::Cast<ATestCharacter>(FindOverlappingPlayer(Event.HitComponentName));
            FAnimNode_SequencePlayer* Outgoing = FindAttackPlayer(Avatar, GrabEnter);
            if (Target == nullptr || Outgoing == nullptr || FindAttackPlayer(Avatar, GrabExit) == nullptr) {
                return;
            }

            const UAbilitySystemComponent* TargetASC = UAbilitySystemComponent::Find(Target);
            if (TargetASC == nullptr || !TargetASC->IsPlaying() || TargetASC->HasMatchingGameplayTag(TAG_Hunter_HitProtected)
                || TargetASC->GetNumericAttribute(UCharacterBaseAttributeSet::GetHealthAttribute()) <= 0.0f) {
                return;
            }
            if (!Target->BeginGrabbed()) {
                return;
            }

            mGrabbedTarget = CoreUObject::MakeObjectRef(Target);
            mPreparedAttackIndex = GrabExit;
            mPreparedCooldown = 0.0f;
            if (!PlayPreparedAttack()) {
                CancelAbility();
                return;
            }
            ClearHitWindows();
            Outgoing->SetPaused(true);
            mIgnoreOutgoingAttackNotifies = true;
            return;
        }

        ATestCharacter* Target = mGrabbedTarget.Get();
        if (mLastAttackIndex != GrabExit || Target == nullptr) {
            return;
        }
        if (Event.EventTag == TAG_Character_Event_Grab_Lift) {
            mGrabLifting = true;
            Target->Hunter.PlayGrabbedPose();
        } else if (Event.EventTag == TAG_Character_Event_Grab_Impact && !mGrabImpaled) {
            mGrabImpaled = true;
            UpdateGrabbedTarget(0.0f);
            ApplyWeaponDamage(*GetAbilitySystemComponent(), UAbilitySystemComponent::Find(Target), 3.0f);
        } else if (Event.EventTag == TAG_Character_Event_Grab_Release) {
            const FVector Forward = Avatar->GetActorTransform().mRotation.ForwardVector();
            ReleaseGrabbedTarget(Forward * 30.0f + FVector{0.0f, 0.0f, -4.0f});
        }
    }

    void GA_MeleeAttack::UpdateGrabbedTarget(float DeltaTime) {
        ATestCharacter* Target = mGrabbedTarget.Get();
        if (Target == nullptr || !Target->IsGrabbed()) {
            return;
        }

        ACharacter* Avatar = CoreUObject::Cast<ACharacter>(GetAvatarActor());
        const USkeletalMeshComponent* Mesh = Avatar->GetMesh();
        FTransform Anchor;
        if (!Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex(mGrabImpaled ? "R_Blade" : "L_Hand"), Anchor)) {
            return;
        }

        FVector Position = Anchor.mLocation - FVector{0.0f, 0.0f, 0.30f};
        if (mGrabImpaled) {
            Position += Anchor.mRotation.UpVector() * 2.17f;
        } else if (mGrabLifting) {
            FTransform Blade;
            if (Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex("R_Blade"), Blade)) {
                constexpr float LiftDuration = 38.0f / 30.0f;
                mGrabLiftTime += DeltaTime;
                const float Alpha = std::clamp(mGrabLiftTime / LiftDuration, 0.0f, 1.0f);
                Position = Position.Lerp(Blade.mLocation + Blade.mRotation.UpVector() * 2.17f - FVector{0.0f, 0.0f, 0.30f}, Alpha);
                Position.z += 10.0f * 4.0f * Alpha * (1.0f - Alpha);
            }
        }

        FTransform Transform = Target->GetActorTransform();
        Transform.mLocation = mGrabImpaled ? Position : Transform.mLocation.Lerp(Position, std::clamp(DeltaTime * 18.0f, 0.0f, 1.0f));
        Target->SetActorTransform(Transform);
    }

    void GA_MeleeAttack::ReleaseGrabbedTarget(const FVector& Velocity) {
        if (ATestCharacter* Target = mGrabbedTarget.Get()) {
            Target->EndGrabbed(Velocity);
        }
        mGrabbedTarget.Reset();
        mGrabLiftTime = 0.0f;
        mGrabLifting = false;
        mGrabImpaled = false;
    }

    void GA_MeleeAttack::OnAttackHit(const FGameplayEventData&) {
        TryHitPlayer();
    }

    AActor* GA_WeaponAttack::FindOverlappingPlayer(const Core::FString& HitComponentName, std::optional<FTransform>* PreviousPose, Uint64 HitWindowId) const {
        AActor& Avatar = *GetAvatarActor();
        AActor* Player = Avatar.GetWorld()->GetInputTarget();
        const bool TraceHit = Avatar.GetName() == "Malenia";
        if (Player == nullptr || Player == &Avatar) {
            if (TraceHit) MACAW_LOG(LogMeleeAttack, Log, "Hit query: serial={}, window={}, result=NoTarget", GetActivationSerial(), HitWindowId);
            return nullptr;
        }

        const Core::FString ComponentName = HitComponentName.empty() ? "WeaponOverlapBox" : HitComponentName;
        const UPrimitiveComponent* HitComponent = nullptr;
        for (const std::unique_ptr<UActorComponent>& Component : Avatar.GetComponents()) {
            if (Component->GetName() == ComponentName) {
                HitComponent = CoreUObject::Cast<UPrimitiveComponent>(Component.get());
                break;
            }
        }

        if (HitComponent == nullptr) {
            MACAW_LOG(LogMeleeAttack, Warning, "Hit query: serial={}, window={}, component={}, result=MissingComponent", GetActivationSerial(), HitWindowId, ComponentName);
            return nullptr;
        }

        Core::TArray<PhysicsRuntime::FBodyInstance*> Overlaps;
        const auto OverlapsPlayer = [&Overlaps, Player]() {
            return std::any_of(Overlaps.begin(), Overlaps.end(), [Player](const PhysicsRuntime::FBodyInstance* Body) {
                const UPrimitiveComponent* Component = Body->GetOwnerComponent();
                return Component != nullptr && Component->GetOwner() == Player;
            });
        };
        const UBoxComponent* Box = CoreUObject::Cast<UBoxComponent>(HitComponent);
        const auto LogQuery = [&](const FTransform& Pose, const char* Result) {
            if (!TraceHit) return;
            const USphereComponent* Sphere = CoreUObject::Cast<USphereComponent>(HitComponent);
            const float Radius = Sphere != nullptr ? Sphere->GetScaledSphereRadius().GetBase() : 0.0f;
            const FVector Extent = Box != nullptr ? Box->GetScaledBoxExtent() : FVector{Radius, Radius, Radius};
            const FVector Position = Player->GetActorLocation();
            const FVector Center = Pose.mLocation;
            const FQuat Rotation = Pose.mRotation;
            MACAW_LOG(LogMeleeAttack, Log, "Hit query: serial={}, window={}, component={}, result={}, center=({:.3f},{:.3f},{:.3f}), halfExtent=({:.3f},{:.3f},{:.3f}), rotation=({:.3f},{:.3f},{:.3f},{:.3f}), player=({:.3f},{:.3f},{:.3f})",
                GetActivationSerial(), HitWindowId, ComponentName, Result, Center.x, Center.y, Center.z, Extent.x, Extent.y, Extent.z, Rotation.x, Rotation.y, Rotation.z, Rotation.w, Position.x, Position.y, Position.z);
        };
        HitComponent->ComponentOverlapMulti(Overlaps);
        if (OverlapsPlayer()) {
            LogQuery(HitComponent->GetTransform(), "Overlap");
            return Player;
        }

        LogQuery(HitComponent->GetTransform(), "NoOverlap");
        if (PreviousPose == nullptr || Box == nullptr) {
            return nullptr;
        }

        const FTransform Current = Box->GetTransform();
        const std::optional<FTransform> Previous = *PreviousPose;
        *PreviousPose = Current;
        if (!Previous.has_value()) {
            return nullptr;
        }

        const FVector Delta = Current.mLocation - Previous->mLocation;
        const float Angle = 2.0f * std::acos(std::clamp(std::abs(Previous->mRotation.Dot(Current.mRotation)), 0.0f, 1.0f));
        const float Travel = Delta.Length() + Angle * Box->GetScaledBoxExtent().Length();
        const Int32 Steps = static_cast<Int32>(std::ceil(std::clamp(Travel / 0.12f, 1.0f, 24.0f)));
        for (Int32 Step = 1; Step < Steps; ++Step) {
            const float Alpha = static_cast<float>(Step) / static_cast<float>(Steps);
            const FTransform Sample{Previous->mLocation + Delta * Alpha, Previous->mRotation.Slerp(Current.mRotation, Alpha), Current.mScale};
            Box->GetBodyInstance().OverlapMulti(Overlaps, &Sample);
            LogQuery(Sample, OverlapsPlayer() ? "PathOverlap" : "PathNoOverlap");
            if (OverlapsPlayer()) {
                return Player;
            }
        }
        return nullptr;
    }

    bool GA_WeaponAttack::TryHitPlayer(const Core::FString& HitComponentName, float DamageRatio, std::optional<FTransform>* PreviousPose, Uint64 HitWindowId) {
        // A successful weapon parry consumes this melee window before damage.
        AActor* Attacker = GetAvatarActor();
        const bool RequiresBladeContact = Attacker->GetName() == "Malenia"
            && (HitComponentName == "MeleeAttackOverlapBox" || HitComponentName == "ThrustAttackOverlapBox"
                || HitComponentName == "OverheadAttackOverlapBox" || HitComponentName == "SpinningAttackOverlapBox"
                || HitComponentName == "RetreatAttackOverlapBox" || HitComponentName == "FlurryAttackOverlapBox");
        const Core::FString ContactComponentName = RequiresBladeContact ? "WeaponOverlapBox" : HitComponentName;
        ATestCharacter* Hunter = CoreUObject::Cast<ATestCharacter>(Attacker->GetWorld()->GetInputTarget());
        if (Hunter && Hunter!=Attacker && Hunter->Stance()) {
            const bool BuildsBleed=Attacker->GetName()=="Malenia" && DamageRatio>0.f &&
                GetAbilitySystemComponent()->GetNumericAttribute(UCharacterBaseAttributeSet::GetPowerAttribute())>0.f;
            const auto Defender=CoreUObject::MakeObjectRef(UAbilitySystemComponent::Find(Hunter));
            if (Hunter->Stance()->TryMeleeParry(*Attacker, ContactComponentName)) {
                if (BuildsBleed && Defender) ConsumeBleedThreshold(*Defender.Get());
                if (Attacker->GetName() == "Malenia") MACAW_LOG(LogMeleeAttack, Log, "Hit result: serial={}, window={}, result=Parried, component={}", GetActivationSerial(), HitWindowId, ContactComponentName);
                return true;
            }
        }
        AActor* Player = FindOverlappingPlayer(HitComponentName, PreviousPose, HitWindowId);
        if (Player == nullptr) return false;
        if (RequiresBladeContact && FindOverlappingPlayer(ContactComponentName, nullptr, HitWindowId) == nullptr) {
            if (Attacker->GetName() == "Malenia") MACAW_LOG(LogMeleeAttack, Log, "Hit result: serial={}, window={}, result=BladeContactMissing", GetActivationSerial(), HitWindowId);
            return false;
        }

        UAbilitySystemComponent* Target = UAbilitySystemComponent::Find(Player);
        const FGameplayAttribute Health = UCharacterBaseAttributeSet::GetHealthAttribute();
        const float Before = Target != nullptr ? Target->GetNumericAttribute(Health) : 0.0f;
        const bool TargetPlaying = Target != nullptr && Target->IsPlaying();
        const float Damage = GetAbilitySystemComponent()->GetNumericAttribute(UCharacterBaseAttributeSet::GetPowerAttribute()) * DamageRatio;
        const bool TraceHit = Attacker->GetName() == "Malenia";
        const CoreUObject::TObjectRef<UAbilitySystemComponent> TargetRef = CoreUObject::MakeObjectRef(Target);
        const bool Applied = ApplyWeaponDamage(*GetAbilitySystemComponent(), Target, DamageRatio);
        if (TraceHit) {
            const char* Result = Applied ? "DamageApplied" : !TargetPlaying ? "NoActiveTargetAbilitySystem" : Before <= 0.0f ? "TargetDead" : Damage <= 0.0f ? "NoPositiveDamage" : "DamageEffectRejected";
            const float After = TargetRef ? TargetRef.Get()->GetNumericAttribute(Health) : Before;
            MACAW_LOG(LogMeleeAttack, Log, "Hit result: serial={}, window={}, result={}, requestedDamage={:.3f}, healthBefore={:.3f}, healthAfter={:.3f}", GetActivationSerial(), HitWindowId, Result, Damage, Before, After);
        }
        return Applied;
    }

    void GA_WeaponAttack::ListenForHitWindows(const FGameplayTag& AbilityTag) {
        ClearHitWindows();
        mHitWindowAbilityTag = AbilityTag;
        ListenForGameplayEvent(TAG_Character_Event_Attack_HitWindow_Begin, &GA_WeaponAttack::OnHitWindowEvent);
        ListenForGameplayEvent(TAG_Character_Event_Attack_HitWindow_Tick, &GA_WeaponAttack::OnHitWindowEvent);
        ListenForGameplayEvent(TAG_Character_Event_Attack_HitWindow_End, &GA_WeaponAttack::OnHitWindowEvent);
    }

    void GA_WeaponAttack::ClearHitWindows() {
        mHitWindows.clear();
    }

    void GA_WeaponAttack::OnEndAbility(bool) {
        ClearHitWindows();
    }

    void GA_WeaponAttack::OnHitWindowEvent(const FGameplayEventData& Event) {
        const bool TraceHit = GetAvatarActor()->GetName() == "Malenia";
        if (Event.SourceAbilityTag != mHitWindowAbilityTag || Event.HitWindowId == 0) {
            if (TraceHit && Event.EventTag == TAG_Character_Event_Attack_HitWindow_Begin) {
                MACAW_LOG(LogMeleeAttack, Log, "Hit window: serial={}, window={}, result=UnexpectedAbilityTagOrId", GetActivationSerial(), Event.HitWindowId);
            }
            return;
        }
        if (Event.EventTag == TAG_Character_Event_Attack_HitWindow_End) {
            if (TraceHit) {
                const auto Window = mHitWindows.find(Event.HitWindowId);
                const char* Result = Window == mHitWindows.end() ? "UnregisteredOrCleared" : Window->second.Consumed ? "Consumed" : "NoConfirmedHit";
                MACAW_LOG(LogMeleeAttack, Log, "Hit window: serial={}, window={}, phase=End, result={}", GetActivationSerial(), Event.HitWindowId, Result);
            }
            mHitWindows.erase(Event.HitWindowId);
            return;
        }
        if (Event.EventTag == TAG_Character_Event_Attack_HitWindow_Begin) {
            mHitWindows.try_emplace(Event.HitWindowId);
            if (TraceHit) MACAW_LOG(LogMeleeAttack, Log, "Hit window: serial={}, window={}, phase=Begin, component={}", GetActivationSerial(), Event.HitWindowId, Event.HitComponentName);
        }
        const auto Window = mHitWindows.find(Event.HitWindowId);
        if (Window == mHitWindows.end() || Window->second.Consumed) {
            return;
        }
        if (!CanProcessHitWindow()) {
            if (TraceHit) MACAW_LOG(LogMeleeAttack, Log, "Hit query: serial={}, window={}, result=AttackNotReady", GetActivationSerial(), Event.HitWindowId);
            Window->second.PreviousPose.reset();
            return;
        }

        // Applying the effect can end this ability or synchronously dispatch another event.
        Window->second.Consumed = true;
        std::optional<FTransform> PreviousPose = Window->second.PreviousPose;
        const bool SampleWeaponPath = ShouldSampleWeaponPath() && Event.HitComponentName == "WeaponOverlapBox";
        if (!TryHitPlayer(Event.HitComponentName, Event.EventMagnitude, SampleWeaponPath ? &PreviousPose : nullptr, Event.HitWindowId)) {
            const auto Pending = mHitWindows.find(Event.HitWindowId);
            if (Pending != mHitWindows.end()) {
                Pending->second.Consumed = false;
                Pending->second.PreviousPose = PreviousPose;
            }
        }
    }

    bool GA_MeleeAttack::CanProcessHitWindow() const {
        return !mWaitingForAim && mChainAttackCount > 0 && mComboDodgeEndedHandle == 0;
    }

    bool GA_MeleeAttack::ShouldSampleWeaponPath() const {
        if (mLastAttackIndex < 0) {
            return false;
        }
        const std::string_view AttackName = AttackPlayerNames[mLastAttackIndex];
        return AttackName == "SideSlash" || AttackName == "Slash_2";
    }

    void GA_MeleeAttack::UpdateKickTrail(const USkeletalMeshComponent& Mesh) {
        if ((mLastAttackIndex != TrackKick && mLastAttackIndex != LongTrackKick) || !CanProcessHitWindow() || !Mesh.GetAnimInstance()->GetBoolVariable("Attacking")) {
            return;
        }

        AActor* Avatar = GetAvatarActor();
        const FAnimNode_SequencePlayer* Player = FindAttackPlayer(Avatar, mLastAttackIndex);
        const bool LongKick = mLastAttackIndex == LongTrackKick;
        const double TrailStartTime = (LongKick ? 23.0 : 21.0) / 30.0;
        const double TrailEndTime = (LongKick ? 33.0 : 34.0) / 30.0;
        const double AnimationTime = Player != nullptr ? Player->GetAccumulatedTime() : 0.0;
        if (AnimationTime < TrailStartTime || AnimationTime >= TrailEndTime) {
            StopKickTrail();
            return;
        }

        UParticleSystemComponent* Trail = FindParticleSystemComponent(*Avatar, "KickTrail");
        if (Trail == nullptr) {
            return;
        }
        FTransform FootTransform;
        if (!Mesh.GetBoneWorldTransform(Mesh.GetBoneIndex(LongKick ? "L_Toe0" : "R_Toe0"), FootTransform)) {
            return;
        }

        FTransform Transform = Trail->GetTransform();
        Transform.mLocation = FootTransform.mLocation;
        if (!mKickTrailStarted) {
            Transform.mRotation = Avatar->GetActorTransform().mRotation;
        }
        Trail->SetTransform(Transform);
        if (!mKickTrailStarted) {
            Trail->ActivateSystem(true);
            mKickTrailStarted = true;
        }
    }

    void GA_MeleeAttack::StopKickTrail() {
        if (!mKickTrailStarted) {
            return;
        }
        if (AActor* Avatar = GetAvatarActor()) {
            if (UParticleSystemComponent* Trail = FindParticleSystemComponent(*Avatar, "KickTrail")) {
                Trail->DeactivateSystem();
            }
        }
        mKickTrailStarted = false;
    }

    void GA_MeleeAttack::UpdateHiltSparks(const USkeletalMeshComponent& Mesh) {
        if (mHiltSparkTime < 0.0 || !CanProcessHitWindow() || !Mesh.GetAnimInstance()->GetBoolVariable("Attacking")) {
            return;
        }

        AActor* Avatar = GetAvatarActor();
        const FAnimNode_SequencePlayer* Player = FindAttackPlayer(Avatar, mLastAttackIndex);
        if (Player == nullptr || Player->GetAccumulatedTime() < mHiltSparkTime) {
            return;
        }

        mHiltSparkTime = -1.0;
        UParticleSystemComponent* Sparks = FindParticleSystemComponent(*Avatar, "HiltSparks");
        FTransform BladeTransform;
        if (Sparks == nullptr || !Mesh.GetBoneWorldTransform(Mesh.GetBoneIndex("R_Blade"), BladeTransform)) {
            return;
        }

        FTransform Transform = Sparks->GetTransform();
        Transform.mLocation = BladeTransform.mLocation + BladeTransform.mRotation.UpVector() * 0.08f;
        Sparks->SetTransform(Transform);
        Sparks->ActivateSystem(true);
        if (AEnemyCharacter* Enemy = CoreUObject::Cast<AEnemyCharacter>(Avatar)) {
            Enemy->FlashHiltLight(Transform.mLocation);
        }
    }

    void GA_MeleeAttack::OnBladeTrailHitWindow(const FGameplayEventData& Event) {
        if (Event.SourceAbilityTag != TAG_Character_Ability_Attack_Melee) {
            return;
        }
        if (Event.EventTag == TAG_Character_Event_Attack_HitWindow_End) {
            if (mBladeTrailHitWindowId == Event.HitWindowId) {
                StopBladeTrail();
            }
            return;
        }

        const bool Begin = Event.EventTag == TAG_Character_Event_Attack_HitWindow_Begin;
        if (!CanProcessHitWindow() || mIgnoreOutgoingAttackNotifies || mLastAttackIndex == TrackKick
            || mLastAttackIndex == LongTrackKick || mLastAttackIndex == GrabEnter || mLastAttackIndex == GrabExit
            || (!Begin && mBladeTrailHitWindowId != 0 && mBladeTrailHitWindowId != Event.HitWindowId)) {
            return;
        }

        AActor* Avatar = GetAvatarActor();
        UParticleSystemComponent* Trail = FindParticleSystemComponent(*Avatar, "BladeTrail");
        const ACharacter* Character = CoreUObject::Cast<ACharacter>(Avatar);
        const USkeletalMeshComponent* Mesh = Character != nullptr ? Character->GetMesh() : nullptr;
        FTransform BladeTransform;
        if (Trail == nullptr || Mesh == nullptr || !Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex("R_Blade"), BladeTransform)) {
            return;
        }

        constexpr float BladeTrailCenterOffset = 1.36f;
        FTransform Transform = Trail->GetTransform();
        Transform.mLocation = BladeTransform.mLocation + BladeTransform.mRotation.UpVector() * BladeTrailCenterOffset;
        Transform.mRotation = BladeTransform.mRotation;
        Trail->SetTransform(Transform);
        if (mBladeTrailHitWindowId == 0) {
            Trail->ActivateSystem(true);
        }
        mBladeTrailHitWindowId = Event.HitWindowId;
    }

    void GA_MeleeAttack::StopBladeTrail() {
        if (mBladeTrailHitWindowId == 0) {
            return;
        }
        if (AActor* Avatar = GetAvatarActor()) {
            if (UParticleSystemComponent* Trail = FindParticleSystemComponent(*Avatar, "BladeTrail")) {
                Trail->DeactivateSystem();
            }
        }
        mBladeTrailHitWindowId = 0;
    }

    void UAnimNotifyState_MeleeHit::SendHitWindowEvent(Engine::USkeletalMeshComponent& Mesh, const FGameplayTag& EventTag) const {
        AActor* Owner = Mesh.GetOwner();
        FGameplayEventData Payload;
        Payload.Instigator = CoreUObject::MakeObjectRef(Owner);
        Payload.SourceAbilityTag = mResolvedAbilityTag;
        Payload.HitWindowId = mHitWindowId;
        Payload.HitComponentName = mHitComponentName;
        Payload.EventMagnitude = mDamageRatio;
        SendGameplayEventToActor(Owner, EventTag, Payload);
    }

    void UAnimNotifyState_MeleeHit::NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString&, double) {
        mResolvedAbilityTag = FGameplayTag::Find(mSourceAbilityTag);
        if (!mResolvedAbilityTag.IsValid()) return;
        static std::atomic<Uint64> NextHitWindowId = 1;
        mHitWindowId = NextHitWindowId.fetch_add(1, std::memory_order_relaxed);
        SendHitWindowEvent(Mesh, TAG_Character_Event_Attack_HitWindow_Begin);
    }

    void UAnimNotifyState_MeleeHit::NotifyTick(Engine::USkeletalMeshComponent& Mesh, const Core::FString&, float) {
        if (mResolvedAbilityTag.IsValid()) SendHitWindowEvent(Mesh, TAG_Character_Event_Attack_HitWindow_Tick);
    }

    void UAnimNotifyState_MeleeHit::NotifyEnd(Engine::USkeletalMeshComponent& Mesh, const Core::FString&) {
        if (mResolvedAbilityTag.IsValid()) SendHitWindowEvent(Mesh, TAG_Character_Event_Attack_HitWindow_End);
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
        if (!Dodge->TryActivateForCombo(GetAvatarActor()->GetName() == "Malenia")) {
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
            && !Cancelled && !HasReachedChainLimit() && PrepareAttack(0.0f, true, true, nullptr, true) > 0.0f && QueuePreparedAttack()) {
            return;
        }

        if (IsActive()) {
            FinishAttackChain();
        }
    }

    void GA_MeleeAttack::OnEndAbility(bool Cancelled) {
        mQuickCounter = false;
        mPlayingTestPattern = false;
        StopBladeTrail();
        StopKickTrail();
        mHiltSparkTime = -1.0;
        GA_WeaponAttack::OnEndAbility(Cancelled);
        ReleaseGrabbedTarget(FVector{});
        if (mDelayedAttackIndex >= 0) {
            if (FAnimNode_SequencePlayer* Player = FindAttackPlayer(GetAvatarActor(), mDelayedAttackIndex)) {
                Player->mPlayRate = 1.0f;
            }
            mDelayedAttackIndex = -1;
        }
        mWaitingForAim = false;
        mTurnInPlaceIndex = -1;
        mPreparedAttackIndex = -1;
        if (mComboDodgeEndedHandle != 0) {
            GetAbilitySystemComponent()->mOnAbilityEnded.Remove(mComboDodgeEndedHandle);
            mComboDodgeEndedHandle = 0;
        }
    }

    void GA_MeleeAttack::OnCheckCombo(const FGameplayEventData&) {
        if (mComboChecked || mIgnoreOutgoingAttackNotifies || !CanProcessHitWindow() || mLastAttackIndex < 0) {
            return;
        }
        mComboChecked = true;

        const bool JumpFollowUp = mLastAttackIndex == JumpDownwardSlashEnter;
        if (mPlayingTestPattern && !JumpFollowUp) {
            return;
        }
        FAnimNode_SequencePlayer* Outgoing = FindAttackPlayer(GetAvatarActor(), mLastAttackIndex);
        if (Outgoing == nullptr) {
            return;
        }

        static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
        if (JumpFollowUp) {
            mPreparedAttackIndex = JumpDownwardSlashExit;
            mPreparedCooldown = 0.0f;
        } else {
            const Engine::AActor* Avatar = GetAvatarActor();
            const Engine::AActor* Target = Avatar->GetWorld()->GetInputTarget();
            if (Target == nullptr || Target == Avatar || HasReachedChainLimit()) {
                return;
            }

            const FTransform Transform = Avatar->GetActorTransform();
            const FVector Offset = Target->GetActorLocation() - Transform.mLocation;
            const FVector HorizontalOffset = FVector{Offset.x, Offset.y, 0.0f};
            const FRotator Facing = FRotator{Transform.mRotation};
            const float TargetYaw = HorizontalOffset.LengthSquared() > 0.0001f ? HorizontalOffset.Rotation().yaw : Facing.yaw;
            const float YawError = std::remainder(TargetYaw - Facing.yaw, 360.0f);
            if (std::abs(YawError) > 22.0f || HorizontalOffset.LengthSquared() > 4.5f * 4.5f) {
                return;
            }

            mPreparedAttackIndex = -1;
            if (PrepareAttack(0.0f, true, true, &ComboTargets[mLastAttackIndex]) <= 0.0f) {
                return;
            }

            const double ComboChance = mChainAttackCount == 1 ? 0.70 : 0.40;
            std::bernoulli_distribution ShouldCombo{ComboChance};
            if (!ShouldCombo(Random)) {
                mPreparedAttackIndex = -1;
                return;
            }
        }

        if (PlayPreparedAttack()) {
            ClearHitWindows();
            Outgoing->SetPaused(true);
            std::bernoulli_distribution DelayFollowUp{0.25};
            mComboChecked = JumpFollowUp;
            if (!JumpFollowUp && DelayFollowUp(Random)) {
                if (FAnimNode_SequencePlayer* Incoming = FindAttackPlayer(GetAvatarActor(), mLastAttackIndex)) {
                    Incoming->mPlayRate = 0.70f;
                    mDelayedAttackIndex = mLastAttackIndex;
                }
            }
            mIgnoreOutgoingAttackNotifies = true;
        }
    }

    void GA_MeleeAttack::OnAttackEnd(const FGameplayEventData&) {
        if (mIgnoreOutgoingAttackNotifies) {
            return;
        }
        StopBladeTrail();
        StopKickTrail();
        ClearHitWindows();
        if (mPlayingTestPattern) {
            EndAbility();
            return;
        }
        MACAW_LOG(LogMeleeAttack, Log, "Melee attack end notify received: serial={}", GetActivationSerial());
        const bool ReachedLimit = HasReachedChainLimit();
        if (!mComboChecked && !ReachedLimit && GetTargetDistance() <= 3.6f && PrepareAttack(0.0f, true, true) > 0.0f) {
            if (TryComboDodge() || QueuePreparedAttack()) {
                return;
            }
        }

        SetAnimationStateBool("Attacking", false);
        constexpr float BackstepDistance = 1.8f;
        if (ReachedLimit && GetAvatarActor()->GetName() != "Malenia"
            && GetTargetDistance() <= BackstepDistance && SetAnimationStateBool("Backstepping", true)) {
            return;
        }
        FinishAttackChain();
    }

    void GA_MeleeAttack::OnBackstepEnd(const FGameplayEventData&) {
        SetAnimationStateBool("Backstepping", false);
        FinishAttackChain();
    }

    void GA_MeleeAttack::FinishAttackChain() {
        if (mChainAttackCount == 0) {
            CancelAbility();
            return;
        }

        mRestUntil = GetAvatarActor()->GetWorld()->GetTimeSeconds() + mRestTime;
        MACAW_LOG(LogMeleeAttack, Log, "Melee rest started: seconds={}, attacks={}", mRestTime, mChainAttackCount);
        EndAbility();
    }


}
