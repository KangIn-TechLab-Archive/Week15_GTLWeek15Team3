#pragma once

#include "Engine/AbilitySystem/UAttributeSet.h"
#include "UCombatAttributeSet.generated.h"

namespace Engine {
    UCLASS()
    class UCombatAttributeSet : public Engine::UAttributeSet {
        GENERATED_BODY()

    public:
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Health)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, MaxHealth)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Mana)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, MaxMana)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, AttackPower)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Damage)

        void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
        void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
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
