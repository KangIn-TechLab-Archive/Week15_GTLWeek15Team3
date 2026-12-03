#include "Engine/AbilitySystem/Examples/GE_Combat.h"
#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GE_Damage::GE_Damage() {
        Modifiers.push_back({UCombatAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Data_Damage)});
        GameplayCues.push_back(TAG_GameplayCue_Hit_Slash);
    }

    GE_SlashCost::GE_SlashCost() {
        Modifiers.push_back({UCombatAttributeSet::GetManaAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(-10.0f)});
    }
}
