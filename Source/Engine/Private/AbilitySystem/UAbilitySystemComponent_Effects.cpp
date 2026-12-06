#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "Engine/AbilitySystem/UGameplayEffectExecutionCalculation.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"
#include <algorithm>
#include <cmath>

namespace Engine {
    FGameplayEffectSpec UAbilitySystemComponent::MakeOutgoingSpec(const CoreUObject::UClass* Class, float Level) const {
        FGameplayEffectSpec Spec;
        Spec.Def = UGameplayEffect::GetDefault(Class);
        Spec.Level = Level;
        Spec.Instigator = CoreUObject::MakeObjectRef(GetAvatarActor());
        Spec.EffectCauser = Spec.Instigator;
        return Spec;
    }

    FActiveGameplayEffectHandle UAbilitySystemComponent::ApplyGameplayEffectSpecToTarget(
        const FGameplayEffectSpec& Spec, UAbilitySystemComponent* Target, bool* OutApplied) {
        if (OutApplied) *OutApplied = false;
        if (!IsPlaying() || !Target || GetWorld() != Target->GetWorld()) return {};
        return Target->ApplyGameplayEffectSpecToSelf(Spec, OutApplied);
    }

    FActiveGameplayEffectHandle UAbilitySystemComponent::ApplyGameplayEffectSpecToSelf(
        const FGameplayEffectSpec& Spec, bool* OutApplied) {
        if (OutApplied) *OutApplied = false;
        if (!IsPlaying() || !Spec.IsValid() || !Spec.Def->ApplicationTagRequirements.RequirementsMet(mTags)) return {};
        UWorld::FDispatchScope Scope{GetWorld()};
        FScopedEffectLock Lock{*this};
        const auto& Def = *Spec.Def;
        for (const auto& Mod : Def.Modifiers) {
            float Magnitude{};
            if (!FindAttributeSetFor(Mod.Attribute) || !Mod.ModifierMagnitude.Evaluate(Spec, Magnitude)) return {};
        }
        if (Def.DurationPolicy == EGameplayEffectDurationType::Instant) {
            const bool Applied = ExecuteSpec(Spec);
            if (OutApplied) *OutApplied = Applied;
            return {};
        }

        const float Now = GetWorld()->GetTimeSeconds();
        float Duration = -1;
        if (Def.DurationPolicy == EGameplayEffectDurationType::HasDuration &&
            (!Def.DurationMagnitude.Evaluate(Spec, Duration) || Duration <= 0 || !std::isfinite(Now + Duration))) return {};
        if (Def.Period > 0 && (Now + Def.Period <= Now || !std::isfinite(Now + Def.Period))) return {};

        const bool DecayStacks = Def.StackExpirationPolicy == EGameplayEffectStackingExpirationPolicy::RemoveSingleStackAndRefreshDuration;
        if (DecayStacks) {
            ProcessActiveEffectTime(Now);
            if (!IsPlaying()) return {};
        }

        if (Def.StackingType == EGameplayEffectStackingType::AggregateByTarget) {
            for (auto& Active : mActiveEffects) {
                if (Active.bPendingRemove || Active.Spec.Def != &Def) continue;
                const auto Handle = Active.Handle;
                Active.StackCount += std::min(Spec.StackCount, Def.StackLimitCount - Active.StackCount);
                if (!DecayStacks) {
                    Active.StartTime = Now;
                    Active.Duration = Duration;
                }
                if (OutApplied) *OutApplied = true;
                RecalculateModifiedAttributes(Def);
                return Handle;
            }
        }

        const auto Handle = FActiveGameplayEffectHandle::New();
        mActiveEffects.push_back({Handle, Spec, Now, Duration, Now + Def.Period, std::min(Spec.StackCount, Def.StackLimitCount)});
        for (const auto& Ability : mAbilitySpecs) {
            if (Ability.Instance->CooldownGameplayEffectClass == Def.GetClass()) {
                mActiveEffects.back().bAbilityCooldown = true;
                break;
            }
        }
        if (OutApplied) *OutApplied = true;
        mTags.UpdateTagCountDeferred(Def.GrantedTags, +1);
        mBlockedAbilityTags.UpdateTagCountDeferred(Def.BlockAbilityTags, +1);
        RecalculateModifiedAttributes(Def);
        mTags.BroadcastPendingEvents();
        mBlockedAbilityTags.BroadcastPendingEvents();
        if (IsPlaying() && FindActiveEffect(Handle)) CancelAbilities(&Def.CancelAbilityTags);
        if (IsPlaying() && FindActiveEffect(Handle) && Def.Period > 0 && Def.bExecutePeriodicEffectOnApplication) {
            ExecuteSpec(Spec, Handle);
        }
        if (IsPlaying() && FindActiveEffect(Handle)) InvokeGameplayCues(Spec, Handle, EGameplayCueEvent::OnActive);
        if (IsPlaying() && FindActiveEffect(Handle)) InvokeGameplayCues(Spec, Handle, EGameplayCueEvent::WhileActive);
        if (IsPlaying() && FindActiveEffect(Handle)) OnActiveEffectAdded.Broadcast(Handle);
        return Handle;
    }

    bool UAbilitySystemComponent::ExecuteSpec(const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle Handle) {
        auto Mods = Spec.Def->Modifiers;
        if (Spec.Def->Execution) {
            auto Object = Spec.Def->Execution->CreateInstance();
            if (!Object || !Object->IsA<UGameplayEffectExecutionCalculation>()) return false;
            UGameplayEffectExecutionCalculation::FOutput Output;
            static_cast<UGameplayEffectExecutionCalculation*>(Object.get())->Execute(
                Spec, Find(Spec.Instigator.Get()), *this, Output);
            if (!IsPlaying()) return false;
            Mods.insert(Mods.end(), Output.Modifiers.begin(), Output.Modifiers.end());
        }
        Core::TArray<float> Magnitudes(Mods.size());
        for (size_t I = 0; I < Mods.size(); ++I) {
            if (!FindAttributeSetFor(Mods[I].Attribute) ||
                !Mods[I].ModifierMagnitude.Evaluate(Spec, Magnitudes[I])) return false;
        }
        for (size_t I = 0; I < Mods.size() && IsPlaying(); ++I) {
            const auto& Mod = Mods[I];
            const auto& Attr = Mod.Attribute;
            const float Old = GetNumericAttributeBase(Attr);
            const float M = Magnitudes[I];
            float Value = Old;
            switch (Mod.ModifierOp) {
            case EGameplayModOp::AddBase:
            case EGameplayModOp::AddFinal: Value += M; break;
            case EGameplayModOp::MultiplyAdditive:
            case EGameplayModOp::MultiplyCompound: Value *= M; break;
            case EGameplayModOp::DivideAdditive:
                if (M == 0) continue;
                Value /= M;
                break;
            case EGameplayModOp::Override: Value = M; break;
            }
            if (!std::isfinite(Value)) continue;
            SetNumericAttributeBase(Attr, Value);
            if (IsPlaying()) FindAttributeSetFor(Attr)->PostGameplayEffectExecute({Spec, Attr, M, Old, *this});
        }
        if (IsPlaying()) InvokeGameplayCues(Spec, Handle, EGameplayCueEvent::Executed);
        return true;
    }

    UAbilitySystemComponent::FScopedEffectLock::~FScopedEffectLock() {
        if (--Owner.mScopeLockCount != 0) return;
        std::erase_if(Owner.mAbilitySpecs, [](const auto& Spec) { return Spec.bPendingRemove; });
        std::erase_if(Owner.mActiveEffects, [](const auto& Effect) { return Effect.bPendingRemove; });
    }

    FActiveGameplayEffect* UAbilitySystemComponent::FindActiveEffect(FActiveGameplayEffectHandle Handle) {
        for (auto& Effect : mActiveEffects) {
            if (Effect.Handle == Handle && !Effect.bPendingRemove) return &Effect;
        }
        return nullptr;
    }

    void UAbilitySystemComponent::RecalculateModifiedAttributes(const UGameplayEffect& Def) {
        if (Def.Period > 0) return; // Periodic modifiers execute on Base.
        for (const auto& Mod : Def.Modifiers) {
            if (!IsPlaying()) break;
            RecalculateAttribute(Mod.Attribute);
        }
    }

    FActiveGameplayEffectHandle UAbilitySystemComponent::FindAggregatedEffect(const CoreUObject::UClass* Class) const {
        for (const auto& Effect : mActiveEffects)
            if (!Effect.bPendingRemove && Effect.Spec.Def && Effect.Spec.Def->GetClass()==Class &&
                Effect.Spec.Def->StackingType==EGameplayEffectStackingType::AggregateByTarget)
                return Effect.Handle;
        return {};
    }

    Int32 UAbilitySystemComponent::GetActiveEffectStackCount(FActiveGameplayEffectHandle Handle) const {
        for (const FActiveGameplayEffect& Effect : mActiveEffects) {
            if (Effect.Handle == Handle && !Effect.bPendingRemove) return Effect.StackCount;
        }
        return 0;
    }

    bool UAbilitySystemComponent::RemoveActiveGameplayEffect(FActiveGameplayEffectHandle Handle, Int32 Stacks) {
        auto* Effect = FindActiveEffect(Handle);
        if (!Effect) return false;
        UWorld::FDispatchScope Scope{GetWorld()};
        FScopedEffectLock Lock{*this};
        const auto& Def = *Effect->Spec.Def;
        if (Stacks > 0 && Stacks < Effect->StackCount) {
            Effect->StackCount -= Stacks;
            RecalculateModifiedAttributes(Def);
            return true;
        }
        const auto RemovedSpec = Effect->Spec;
        Effect->bPendingRemove = true;
        mTags.UpdateTagCountDeferred(Def.GrantedTags, -1);
        mBlockedAbilityTags.UpdateTagCountDeferred(Def.BlockAbilityTags, -1);
        RecalculateModifiedAttributes(Def);
        mTags.BroadcastPendingEvents();
        mBlockedAbilityTags.BroadcastPendingEvents();
        InvokeGameplayCues(RemovedSpec, Handle, EGameplayCueEvent::Removed);
        OnActiveEffectRemoved.Broadcast(Handle);
        return true;
    }

    Int32 UAbilitySystemComponent::RemoveActiveEffectsWithGrantedTags(const FGameplayTagContainer& Tags) {
        UWorld::FDispatchScope Scope{GetWorld()};
        Core::TArray<FActiveGameplayEffectHandle> Handles;
        for (const auto& Effect : mActiveEffects) {
            if (!Effect.bPendingRemove && Effect.Spec.Def->GrantedTags.HasAny(Tags)) Handles.push_back(Effect.Handle);
        }
        Int32 Count{};
        for (const auto Handle : Handles) {
            if (RemoveActiveGameplayEffect(Handle)) ++Count;
        }
        return Count;
    }
}
