#pragma once

#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "UGameplayEffectExecutionCalculation.generated.h"

namespace Engine {
    class UAbilitySystemComponent;

    UCLASS(Abstract)
    class UGameplayEffectExecutionCalculation : public CoreUObject::UObject {
        GENERATED_BODY()
    public:
        struct FOutput { Core::TArray<FGameplayModifierInfo> Modifiers; };
        virtual void Execute(const FGameplayEffectSpec& Spec, UAbilitySystemComponent* Source,
                             UAbilitySystemComponent& Target, FOutput& Out) const = 0;
    };
}
