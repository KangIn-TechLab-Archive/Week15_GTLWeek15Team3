#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "Core/Log/Log.h"
#include "CoreUObject/FObjectRegistry.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Engine/AbilitySystem/FActiveGameplayEffect.h"
#include "Engine/AbilitySystem/UGameplayEffectExecutionCalculation.h"

#include <cmath>
#include <limits>
#include <memory>
#include <unordered_map>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogGameplayEffect, Log, All);
        using EType = FGameplayEffectMagnitude::EType;

        bool ValidMagnitude(const FGameplayEffectMagnitude& M) {
            if (M.mType == EType::ScalableFloat) return std::isfinite(M.mValue);
            return M.mType == EType::SetByCaller && M.mSetByCallerTag.IsValid();
        }
    }

    FGameplayEffectMagnitude FGameplayEffectMagnitude::Constant(float Value) {
        return {EType::ScalableFloat, Value, {}};
    }

    FGameplayEffectMagnitude FGameplayEffectMagnitude::SetByCaller(const FGameplayTag& Tag) {
        return {EType::SetByCaller, 0, Tag};
    }

    bool FGameplayEffectMagnitude::Evaluate(const FGameplayEffectSpec& Spec, float& Out) const {
        if (!ValidMagnitude(*this)) return false;
        if (mType == EType::SetByCaller) {
            const auto It = Spec.SetByCallerMagnitudes.find(mSetByCallerTag.GetTagName());
            if (It == Spec.SetByCallerMagnitudes.end() || !std::isfinite(It->second)) return false;
            Out = It->second;
        } else {
            Out = mValue;
        }
        return true;
    }

    const UGameplayEffect* UGameplayEffect::GetDefault(const CoreUObject::UClass* EffectClass) {
        if (!EffectClass || !EffectClass->IsChildOf(StaticClass()) || !EffectClass->CanCreate()) return nullptr;

        // UObject destructors unregister themselves. Ensure the registry outlives this cache.
        CoreUObject::FObjectRegistry::Get();
        static std::unordered_map<const CoreUObject::UClass*, std::unique_ptr<CoreUObject::UObject>> Defaults;
        auto [It, Created] = Defaults.try_emplace(EffectClass);
        auto& Entry = It->second;
        if (Created) {
            auto Object = EffectClass->CreateInstance();
            auto* Def = static_cast<UGameplayEffect*>(Object.get());
            if (!Def || !Def->IsValid()) {
                MACAW_LOG(LogGameplayEffect, Error, "Invalid gameplay effect definition '{}'", EffectClass->GetName());
                return nullptr;
            }
            Def->mValidatedDefault = true;
            Entry = std::move(Object);
        }
        return static_cast<const UGameplayEffect*>(Entry.get());
    }

    bool UGameplayEffect::IsValid() const {
        if (mValidatedDefault) return true;
        if (!std::isfinite(Period) || Period < 0 || StackLimitCount < 1 ||
            StackingType > EGameplayEffectStackingType::AggregateByTarget) return false;

        if (StackExpirationPolicy > EGameplayEffectStackingExpirationPolicy::RemoveSingleStackAndRefreshDuration ||
            (StackExpirationPolicy == EGameplayEffectStackingExpirationPolicy::RemoveSingleStackAndRefreshDuration &&
                (DurationPolicy != EGameplayEffectDurationType::HasDuration || StackingType == EGameplayEffectStackingType::None))) return false;

        switch (DurationPolicy) {
        case EGameplayEffectDurationType::Instant:
            if (Period != 0 || !GrantedTags.IsEmpty() || !BlockAbilityTags.IsEmpty() ||
                StackingType != EGameplayEffectStackingType::None || StackLimitCount != 1) return false;
            break;
        case EGameplayEffectDurationType::HasDuration:
            if (!ValidMagnitude(DurationMagnitude) ||
                (DurationMagnitude.mType == EType::ScalableFloat && DurationMagnitude.mValue <= 0)) return false;
            break;
        case EGameplayEffectDurationType::Infinite:
            break;
        default:
            return false;
        }
        if (Execution && (!Execution->IsChildOf(UGameplayEffectExecutionCalculation::StaticClass()) ||
                          !Execution->CanCreate())) return false;
        for (const auto& Mod : Modifiers) {
            const auto& M = Mod.ModifierMagnitude;
            if (!Mod.Attribute.IsValid() || !ValidMagnitude(M) || Mod.ModifierOp > EGameplayModOp::Override)
                return false;
            if (Mod.ModifierOp == EGameplayModOp::DivideAdditive && M.mType == EType::ScalableFloat && M.mValue == 0)
                return false;
        }
        return true;
    }

    void FGameplayEffectSpec::SetSetByCallerMagnitude(const FGameplayTag& Tag, float Value) {
        if (Tag.IsValid()) SetByCallerMagnitudes.insert_or_assign(Tag.GetTagName(), Value);
    }

    bool FGameplayEffectSpec::IsValid() const {
        return Def && Def->IsValid() && StackCount > 0 && std::isfinite(Level) && (!bHasHitLocation || HitLocation.IsFinite());
    }

    FActiveGameplayEffectHandle FActiveGameplayEffectHandle::New() {
        static Uint64 LastId{};
        return {++LastId};
    }

    float FActiveGameplayEffect::GetEndTime() const {
        return Duration < 0 ? std::numeric_limits<float>::infinity() : StartTime + Duration;
    }

    bool FActiveGameplayEffect::IsExpired(float Now) const {
        return Duration >= 0 && Now + TimeEpsilon >= GetEndTime();
    }
}
