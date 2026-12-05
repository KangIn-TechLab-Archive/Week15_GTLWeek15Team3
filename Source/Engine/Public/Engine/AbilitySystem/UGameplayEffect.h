#pragma once

#include "Core/ReflectionMacros.h"
#include "CoreUObject/UObject.h"
#include "Engine/AbilitySystem/FGameplayAttribute.h"
#include "Engine/AbilitySystem/FGameplayTagContainer.h"
#include "UGameplayEffect.generated.h"

namespace Engine {
    struct FGameplayEffectSpec;

    enum class EGameplayEffectDurationType : Uint8 { Instant, HasDuration, Infinite };
    enum class EGameplayModOp : Uint8 { AddBase, MultiplyAdditive, DivideAdditive, MultiplyCompound, AddFinal, Override };
    enum class EGameplayEffectStackingType : Uint8 { None, AggregateByTarget };
    enum class EGameplayEffectStackingExpirationPolicy : Uint8 { ClearEntireStack, RemoveSingleStackAndRefreshDuration };

    struct FGameplayEffectMagnitude {
        enum class EType : Uint8 { ScalableFloat, SetByCaller };
        static FGameplayEffectMagnitude Constant(float Value);
        static FGameplayEffectMagnitude SetByCaller(const FGameplayTag& Tag);
        bool Evaluate(const FGameplayEffectSpec& Spec, float& Out) const;

        EType mType{};
        float mValue{};
        FGameplayTag mSetByCallerTag;
    };

    struct FGameplayModifierInfo {
        FGameplayAttribute Attribute;
        EGameplayModOp ModifierOp{};
        FGameplayEffectMagnitude ModifierMagnitude;
    };

    // Configure in the subclass constructor. GetDefault shares one immutable
    // definition between all actors and worlds.
    UCLASS()
    class UGameplayEffect : public CoreUObject::UObject {
        GENERATED_BODY()
    public:
        static const UGameplayEffect* GetDefault(const CoreUObject::UClass* EffectClass);
        template <class T> static const T* GetDefault() {
            return static_cast<const T*>(GetDefault(T::StaticClass()));
        }
        bool IsValid() const;

        EGameplayEffectDurationType DurationPolicy{EGameplayEffectDurationType::Instant};
        FGameplayEffectMagnitude DurationMagnitude;
        float Period{};
        bool bExecutePeriodicEffectOnApplication{true};
        Core::TArray<FGameplayModifierInfo> Modifiers;
        const CoreUObject::UClass* Execution{};
        FGameplayTagContainer AssetTags, GrantedTags, CancelAbilityTags, BlockAbilityTags;
        FGameplayTagRequirements ApplicationTagRequirements;
        Core::TArray<FGameplayTag> GameplayCues;
        EGameplayEffectStackingType StackingType{};
        Int32 StackLimitCount{1};
        EGameplayEffectStackingExpirationPolicy StackExpirationPolicy{};

    private:
        bool mValidatedDefault{};
    };
}
