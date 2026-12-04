#pragma once

#include "CoreUObject/UObject.h"
#include "Engine/AbilitySystem/FGameplayAttribute.h"
#include "UAttributeSet.generated.h"

namespace Engine {
    class AActor;
    class UAbilitySystemComponent;
    struct FGameplayEffectSpec;

    struct FGameplayEffectModCallbackData {
        const FGameplayEffectSpec& EffectSpec;
        FGameplayAttribute EvaluatedAttribute;
        float Magnitude;
        float OldBaseValue;
        UAbilitySystemComponent& Target;
    };

    UCLASS(Abstract)
    class UAttributeSet : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        virtual void PreAttributeChange(const FGameplayAttribute&, float&) {}
        virtual void PreAttributeBaseChange(const FGameplayAttribute&, float&) const {}
        virtual void PostAttributeChange(const FGameplayAttribute&, float, float) {}
        // Called after storing a changed base, before recalculating the current value.
        virtual void PostAttributeBaseChange(const FGameplayAttribute&, float, float) const {}
        virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData&) {}
        UAbilitySystemComponent* GetOwningAbilitySystemComponent() const { return mOwner; }
        AActor* GetOwningActor() const;
        Core::TArray<FGameplayAttribute> GetAllAttributes() const;

    protected:
        void SetAttributeBase(const FGameplayAttribute& Attribute, float Value);

    private:
        friend class UAbilitySystemComponent;
        UAbilitySystemComponent* mOwner{};
    };
}
