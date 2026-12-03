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

    GE_SlashCooldown::GE_SlashCooldown() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(3.0f);
        GrantedTags.AddTag(TAG_Cooldown_Attack_Slash);
    }

    GE_AttackWindow::GE_AttackWindow() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        // Allow time for graph transitions around the 1.53 s attack clip.
        DurationMagnitude = FGameplayEffectMagnitude::Constant(2.5f);
        GrantedTags.AddTag(TAG_State_AttackWindow);
    }

    GE_Stun::GE_Stun() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(1.0f);
        GrantedTags.AddTag(TAG_State_Stunned);
        CancelAbilityTags.AddTag(TAG_Ability_Attack);
        GameplayCues.push_back(TAG_GameplayCue_Status_Stun);
    }

    GE_PowerUp::GE_PowerUp() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(5.0f);
        Modifiers.push_back({UCombatAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(10.0f)});
    }

    GE_PowerMul::GE_PowerMul() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(5.0f);
        Modifiers.push_back({UCombatAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::MultiplyAdditive,
                             FGameplayEffectMagnitude::Constant(1.5f)});
    }
}
