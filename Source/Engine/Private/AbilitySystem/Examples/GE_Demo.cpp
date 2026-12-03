#include "Engine/AbilitySystem/Examples/GE_Demo.h"
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GE_Demo_Damage::GE_Demo_Damage() {
        Modifiers.push_back({UDemoAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Demo_Data_Damage)});
        GameplayCues.push_back(TAG_Demo_GameplayCue_Hit_Slash);
    }

    GE_Demo_SlashCost::GE_Demo_SlashCost() {
        Modifiers.push_back({UDemoAttributeSet::GetManaAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(-10.0f)});
    }

    GE_Demo_SlashCooldown::GE_Demo_SlashCooldown() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(3.0f);
        GrantedTags.AddTag(TAG_Demo_Cooldown_Attack_Slash);
    }

    GE_Demo_AttackWindow::GE_Demo_AttackWindow() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        // Allow time for graph transitions around the 1.53 s attack clip.
        DurationMagnitude = FGameplayEffectMagnitude::Constant(2.5f);
        GrantedTags.AddTag(TAG_Demo_State_AttackWindow);
    }

    GE_Demo_Stun::GE_Demo_Stun() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(1.0f);
        GrantedTags.AddTag(TAG_Demo_State_Stunned);
        CancelAbilityTags.AddTag(TAG_Demo_Ability_Attack);
        GameplayCues.push_back(TAG_Demo_GameplayCue_Status_Stun);
    }

    GE_Demo_PowerUp::GE_Demo_PowerUp() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(5.0f);
        Modifiers.push_back({UDemoAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(10.0f)});
    }

    GE_Demo_PowerMul::GE_Demo_PowerMul() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(5.0f);
        Modifiers.push_back({UDemoAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::MultiplyAdditive,
                             FGameplayEffectMagnitude::Constant(1.5f)});
    }
}
