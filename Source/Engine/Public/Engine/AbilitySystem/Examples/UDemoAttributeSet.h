#pragma once

#include "Engine/AbilitySystem/UAttributeSet.h"
#include "UDemoAttributeSet.generated.h"

namespace Engine {
    UCLASS()
    class UDemoAttributeSet : public Engine::UAttributeSet {
        GENERATED_BODY()

    public:
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, Health)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, MaxHealth)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, Mana)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, MaxMana)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, AttackPower)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, Damage)

        void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
        void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
        void PostAttributeBaseChange(const FGameplayAttribute& Attribute, float Old, float Value) const override;
        void PostAttributeChange(const FGameplayAttribute& Attribute, float Old, float Value) override;
        void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

#ifdef _DEBUG
        bool DebugCheckHealthAddress() const {
            return GetHealthAttribute().GetGameplayAttributeData(*this) == &mHealth;
        }
#endif

    private:
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mHealth{100.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mMaxHealth{100.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mMana{30.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mMaxMana{30.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mAttackPower{20.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mDamage{0.f};
    };
}
