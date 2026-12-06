#pragma once

#include "Engine/AbilitySystem/UAttributeSet.h"
#include "UCharacterBaseAttributeSet.generated.h"

namespace Engine {
    UCLASS()
    class UCharacterBaseAttributeSet : public Engine::UAttributeSet {
        GENERATED_BODY()

    public:
        ATTRIBUTE_ACCESSORS(UCharacterBaseAttributeSet, Health)
        ATTRIBUTE_ACCESSORS(UCharacterBaseAttributeSet, MaxHealth)
        ATTRIBUTE_ACCESSORS(UCharacterBaseAttributeSet, Power)
        ATTRIBUTE_ACCESSORS(UCharacterBaseAttributeSet, Damage)

        void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
        void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
        void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

    protected:
        virtual bool ApplyDeathState(UAbilitySystemComponent& ASC);

    private:
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mHealth{0.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mMaxHealth{0.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mPower{10.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mDamage{0.f};
    };
}
