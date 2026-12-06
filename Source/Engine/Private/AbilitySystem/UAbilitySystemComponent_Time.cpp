#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

#include "Core/Log/Log.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogActiveEffect, Log, All);
    }

    void UAbilitySystemComponent::RecalculateAttribute(const FGameplayAttribute& Attribute) {
        double Base = GetNumericAttributeBase(Attribute);
        double Multiply = 1.0, Divide = 1.0, Compound = 1.0, Final = 0.0;
        Uint64 OverrideId = 0;
        float OverrideValue = 0.f;

        for (const auto& Effect : mActiveEffects) {
            // Periodic effects modify Base on execution, never Current on aggregation.
            if (Effect.bPendingRemove || Effect.Spec.Def->Period > 0.f) continue;
            const double Count = Effect.StackCount;
            for (const auto& Mod : Effect.Spec.Def->Modifiers) {
                if (Mod.Attribute != Attribute) continue;
                float Value{};
                if (!Mod.ModifierMagnitude.Evaluate(Effect.Spec, Value)) continue;
                switch (Mod.ModifierOp) {
                case EGameplayModOp::AddBase:          Base += Count * Value; break;
                case EGameplayModOp::MultiplyAdditive: Multiply += Count * (Value - 1.0); break;
                case EGameplayModOp::DivideAdditive:   Divide += Count * (Value - 1.0); break;
                case EGameplayModOp::MultiplyCompound: Compound *= std::pow(Value, Count); break;
                case EGameplayModOp::AddFinal:         Final += Count * Value; break;
                case EGameplayModOp::Override:
                    if (Effect.Handle.mId >= OverrideId) {
                        OverrideId = Effect.Handle.mId;
                        OverrideValue = Value;
                    }
                    break;
                }
            }
        }

        if (Divide <= 0.0) {
            MACAW_LOG(LogActiveEffect, Warning, "Non-positive divisor for '{}', using 1.", Attribute.GetName());
            Divide = 1.0;
        }
        const double Result = OverrideId ? OverrideValue : Base * Multiply / Divide * Compound + Final;
        if (!std::isfinite(Result) || std::abs(Result) > std::numeric_limits<float>::max()) {
            MACAW_LOG(LogActiveEffect, Error, "Aggregation overflow for '{}'.", Attribute.GetName());
            return;
        }
        SetCurrentValueAndNotify(Attribute, static_cast<float>(Result));
    }

    void UAbilitySystemComponent::Tick(float) {
        if (IsPlaying() && GetWorld()) ProcessActiveEffectTime(GetWorld()->GetTimeSeconds());
    }

    void UAbilitySystemComponent::ProcessActiveEffectTime(float Now) {
        if (!IsPlaying() || mProcessingTime || mActiveEffects.empty() || !std::isfinite(Now)) return;
        UWorld::FDispatchScope Scope{GetWorld()};
        FScopedEffectLock Lock{*this};
        mProcessingTime = true;

        Core::TArray<FActiveGameplayEffectHandle> Handles;
        const float Deadline = Now + FActiveGameplayEffect::TimeEpsilon;
        for (const auto& Effect : mActiveEffects) {
            if (Effect.bPendingRemove) continue;
            if (Effect.IsExpired(Now) || (Effect.Spec.Def->Period > 0.f && Effect.NextPeriodTime <= Deadline)) {
                Handles.push_back(Effect.Handle);
            }
        }
        // Interleave catch-up ticks with expirations. A long frame crossing a
        // regen gate must neither suppress nor grant an entire frame of ticks.
        while (IsPlaying()) {
            FActiveGameplayEffectHandle Handle;
            float Earliest = std::numeric_limits<float>::infinity();
            bool Execute = false;
            for (const auto Candidate : Handles) {
                const auto* Effect = FindActiveEffect(Candidate);
                if (!Effect) continue;
                const bool Tick = Effect->Spec.Def->Period > 0.f &&
                    Effect->NextPeriodTime <= Deadline && !Effect->IsExpired(Effect->NextPeriodTime);
                if (!Tick && !Effect->IsExpired(Now)) continue;
                const float Due = Tick ? Effect->NextPeriodTime : Effect->GetEndTime();
                // At the gate boundary process the preceding interval first.
                const bool Tie = std::abs(Due - Earliest) <= FActiveGameplayEffect::TimeEpsilon;
                if ((!Tie && Due < Earliest) || (Tie && Tick && !Execute)) {
                    Earliest = Due;
                    Handle = Candidate;
                    Execute = Tick;
                }
            }
            if (!Handle.IsValid()) break;
            if (!Execute) {
                FActiveGameplayEffect* Effect = FindActiveEffect(Handle);
                const UGameplayEffect& Def = *Effect->Spec.Def;
                if (Def.StackExpirationPolicy == EGameplayEffectStackingExpirationPolicy::RemoveSingleStackAndRefreshDuration) {
                    const Int32 Remaining = Effect->StackCount - 1;
                    const float NextStart = Effect->GetEndTime();
                    if (NextStart > Effect->StartTime && NextStart + Effect->Duration > NextStart) {
                        Effect->StartTime = NextStart;
                        RemoveActiveGameplayEffect(Handle, 1);
                        MACAW_LOG(LogActiveEffect, Log, "{} stacks: {}/{}", Def.GetClass()->GetName(), Remaining, Def.StackLimitCount);
                        continue;
                    }
                }
                RemoveActiveGameplayEffect(Handle);
                continue;
            }
            auto* Effect = FindActiveEffect(Handle);
            const float Next = Earliest + Effect->Spec.Def->Period;
            Effect->NextPeriodTime = Next > Earliest ? Next : std::numeric_limits<float>::infinity();
            // Callbacks can remove effects or reallocate the active array.
            const FGameplayEffectSpec Spec = Effect->Spec;
            ExecuteSpec(Spec, Handle);
        }
        mProcessingTime = false;
    }

    float UAbilitySystemComponent::GetCooldownTimeRemaining(const FGameplayTagContainer& Tags) {
        if (!IsPlaying() || !GetWorld()) return 0.f;
        UWorld::FDispatchScope Scope{GetWorld()};
        const float Now = GetWorld()->GetTimeSeconds();
        ProcessActiveEffectTime(Now);
        if (!IsPlaying()) return 0.f;
        float Remaining = 0.f;
        for (const auto& Effect : mActiveEffects) {
            if (!Effect.bPendingRemove && Effect.Spec.Def->GrantedTags.HasAny(Tags)) {
                Remaining = std::max(Remaining, Effect.GetEndTime() - Now);
            }
        }
        return Remaining;
    }
}
