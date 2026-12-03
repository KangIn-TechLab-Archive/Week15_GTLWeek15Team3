#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "Engine/AbilitySystem/UGameplayEffectExecutionCalculation.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"
#include <cmath>

namespace Engine {
    FGameplayEffectSpec UAbilitySystemComponent::MakeOutgoingSpec(const CoreUObject::UClass* Class, float Level) const {
        FGameplayEffectSpec Spec;
        Spec.Def = UGameplayEffect::GetDefault(Class);
        Spec.Level = Level;
        Spec.Instigator = CoreUObject::MakeObjectRef(GetOwner());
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
        if (Spec.Def->DurationPolicy != EGameplayEffectDurationType::Instant) return {};
        UWorld::FDispatchScope Scope{GetWorld()};
        const bool Applied = ExecuteSpec(Spec);
        if (OutApplied) *OutApplied = Applied;
        return {};
    }

    bool UAbilitySystemComponent::ExecuteSpec(const FGameplayEffectSpec& Spec) {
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
        return true;
    }

    void UAbilitySystemComponent::RecalculateAttribute(const FGameplayAttribute& Attr) {
        SetCurrentValueAndNotify(Attr, GetNumericAttributeBase(Attr));
    }
}
