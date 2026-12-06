#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    DEFINE_GAMEPLAY_TAG(TAG_Hunter_HitProtected, "State.Hunter.HitProtected");
    DEFINE_GAMEPLAY_TAG(TAG_Data_Healing, "Data.Healing");

    GE_CharacterBase_DecreaseHealth::GE_CharacterBase_DecreaseHealth() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        ApplicationTagRequirements.IgnoreTags.AddTag(TAG_Hunter_HitProtected);
        Modifiers.push_back({UCharacterBaseAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Data_Damage)});
    }

    GE_CharacterBase_IncreaseHealth::GE_CharacterBase_IncreaseHealth() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        Modifiers.push_back({UCharacterBaseAttributeSet::GetHealthAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Data_Healing)});
    }

    GE_CharacterBase_Bleed::GE_CharacterBase_Bleed() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(1.0f);
        StackingType = EGameplayEffectStackingType::AggregateByTarget;
        StackLimitCount = 100;
        StackExpirationPolicy = EGameplayEffectStackingExpirationPolicy::RemoveSingleStackAndRefreshDuration;
        ApplicationTagRequirements.IgnoreTags.AddTag(TAG_State_Dead);
    }

    GE_CharacterBase_BleedDamage::GE_CharacterBase_BleedDamage() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        ApplicationTagRequirements.IgnoreTags.AddTag(TAG_State_Dead);
        Modifiers.push_back({UCharacterBaseAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Data_Damage)});
    }

    GE_CharacterBase_Init::GE_CharacterBase_Init() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        const auto InitialHealth = FGameplayEffectMagnitude::SetByCaller(TAG_Data_MaxHealth);
        // Health is clamped against the current MaxHealth.
        Modifiers.push_back({UCharacterBaseAttributeSet::GetMaxHealthAttribute(), EGameplayModOp::Override, InitialHealth});
        Modifiers.push_back({UCharacterBaseAttributeSet::GetHealthAttribute(), EGameplayModOp::Override, InitialHealth});
    }
}
