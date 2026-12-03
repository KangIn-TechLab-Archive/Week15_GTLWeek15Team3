#include "Engine/AbilitySystem/Examples/GA_MeleeSlash.h"

#include "Engine/AbilitySystem/Examples/GE_Combat.h"
#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AActor.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Core/Log/Log.h"
#include <cmath>
#include <numbers>
#include <utility>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogSlash, Log, All);
    }

    GA_MeleeSlash::GA_MeleeSlash() {
        AbilityTags.AddTag(TAG_Ability_Attack_Melee);
        ActivationOwnedTags.AddTag(TAG_State_Attacking);
        ActivationBlockedTags.AddTag(TAG_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_State_Dead);
        BlockAbilitiesWithTag.AddTag(TAG_Ability_Attack);
        CostGameplayEffectClass = GE_SlashCost::StaticClass();
        CooldownGameplayEffectClass = GE_SlashCooldown::StaticClass();
    }

    void GA_MeleeSlash::ActivateAbility(const FGameplayEventData*) {
        mStarted = false;
        mHitDone = false;
        const Uint64 Serial = GetActivationSerial();
        if (!CommitAbility()) {
            if (GetActivationSerial() == Serial) EndAbility();
            return;
        }
        const auto Window = ApplyGameplayEffectToOwner(GE_AttackWindow::StaticClass());
        // An effect callback may already have cancelled or restarted this skill.
        if (!IsActive() || GetActivationSerial() != Serial) {
            GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Window);
            return;
        }
        if (!Window.IsValid() || !GetAbilitySystemComponent()->HasMatchingGameplayTag(TAG_State_AttackWindow)) {
            CancelAbility();
            return;
        }
        mAttackWindow = Window;
        ListenForGameplayTagChanged(TAG_State_AttackWindow, EGameplayTagEventType::NewOrRemoved,
                                    &GA_MeleeSlash::OnAttackWindowChanged);
        ListenForGameplayEvent(TAG_Event_Attack_Start, &GA_MeleeSlash::OnAttackStart);
        ListenForGameplayEvent(TAG_Event_Attack_Hit, &GA_MeleeSlash::OnAttackHit);
        ListenForGameplayEvent(TAG_Event_Attack_End, &GA_MeleeSlash::OnAttackEnd);
        if (!SetAnimationStateBool("WantsAttack", true)) {
            MACAW_LOG(LogSlash, Warning, "GA_MeleeSlash requires an animation graph with WantsAttack.");
            EndAbility();
        }
    }

    void GA_MeleeSlash::OnAttackStart(const FGameplayEventData&) {
        mStarted = true;
        SetAnimationStateBool("WantsAttack", false);
    }

    void GA_MeleeSlash::OnAttackHit(const FGameplayEventData&) {
        if (!mStarted || mHitDone) return;
        mHitDone = true;
        auto* ASC = GetAbilitySystemComponent();
        const Uint64 Serial = GetActivationSerial();
        const float Power = ASC->GetNumericAttribute(UCombatAttributeSet::GetAttackPowerAttribute());
        for (const auto& Ref : FindMeleeTargets(mRange, mHalfAngleDegrees)) {
            // A target's damage callbacks may cancel us or destroy another target.
            if (!IsActive() || !ASC->IsPlaying() || GetActivationSerial() != Serial) break;
            auto* Target = Ref.Get();
            auto* TargetASC = UAbilitySystemComponent::Find(Target);
            if (!TargetASC || !TargetASC->IsPlaying()) continue;
            auto Spec = MakeOutgoingGameplayEffectSpec(GE_Damage::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Data_Damage, Power);
            Spec.HitLocation = Target->GetActorLocation();
            Spec.bHasHitLocation = true;
            ASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
        }
    }

    void GA_MeleeSlash::OnAttackEnd(const FGameplayEventData&) {
        if (!mStarted) return;
        const Uint64 Serial = GetActivationSerial();
        RemoveAttackWindow();
        if (IsActive() && GetActivationSerial() == Serial) EndAbility();
    }

    void GA_MeleeSlash::OnAttackWindowChanged(const FGameplayTag&, Int32 Count) {
        if (Count == 0 && IsActive() && mAttackWindow.IsValid()) CancelAbility();
    }

    void GA_MeleeSlash::RemoveAttackWindow() {
        // Removing the GE can broadcast Count == 0 synchronously. Disarm first.
        const auto Window = std::exchange(mAttackWindow, {});
        if (Window.IsValid()) GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Window);
    }

    void GA_MeleeSlash::OnEndAbility(bool) {
        RemoveAttackWindow();
    }

    Core::TArray<CoreUObject::TObjectRef<AActor>> GA_MeleeSlash::FindMeleeTargets(
        float Range, float HalfAngleDegrees) const {
        Core::TArray<CoreUObject::TObjectRef<AActor>> Targets;
        const auto* Actor = GetAvatarActor();
        if (!Actor || !Actor->GetWorld()) return Targets;
        const FVector Origin = Actor->GetActorLocation();
        const FVector Forward = Actor->GetActorTransform().mRotation.ForwardVector();
        const float MinDot = std::cos(HalfAngleDegrees * std::numbers::pi_v<float> / 180.f);
        for (const auto* Level : Actor->GetWorld()->GetActiveLevels()) {
            if (!Level) continue;
            for (const auto& Other : Level->GetActors()) {
                if (Other.get() == Actor || !UAbilitySystemComponent::Find(Other.get())) continue;
                const FVector Delta = Other->GetActorLocation() - Origin;
                const float Distance = Delta.Length();
                if (Distance <= Range && Forward.Dot(Delta) >= MinDot * Distance) {
                    Targets.push_back(CoreUObject::MakeObjectRef(Other.get()));
                }
            }
        }
        return Targets;
    }
}
