#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"

#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AActor.h"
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
        const float Before = GetHealth();
        SetHealth(Before - Damage);
        // A Health change delegate may itself have delivered lethal damage.
        if (Before > 0 && GetHealth() <= 0 && Data.Target.IsPlaying() &&
            !Data.Target.HasMatchingGameplayTag(TAG_State_Dead)) {
            FGameplayEventData Event;
            Event.Instigator = Data.EffectSpec.Instigator;
            Event.Target = CoreUObject::MakeObjectRef(GetOwningActor());
            Event.EventMagnitude = Damage;
            Data.Target.HandleGameplayEvent(TAG_Event_Death, Event);
        }
    }
}
