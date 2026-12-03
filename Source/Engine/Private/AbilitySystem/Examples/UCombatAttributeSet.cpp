#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"

#include <algorithm>

namespace Engine {
    void UCombatAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) {
        PreAttributeBaseChange(Attribute, NewValue);
    }

    void UCombatAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const {
        if (Attribute == GetHealthAttribute()) {
            NewValue = std::clamp(NewValue, 0.f, std::max(0.f, GetMaxHealth()));
        } else if (Attribute == GetManaAttribute()) {
            NewValue = std::clamp(NewValue, 0.f, std::max(0.f, GetMaxMana()));
        } else if (Attribute == GetAttackPowerAttribute()) {
            NewValue = std::max(0.f, NewValue);
        }
    }

    void UCombatAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) {
        if (Data.EvaluatedAttribute != GetDamageAttribute()) {
            return;
        }
        const float Damage = GetDamage();
        InitDamage(0.f);
        SetHealth(GetHealth() - Damage);
    }
}
