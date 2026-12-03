#pragma once

#include "Engine/AbilitySystem/FGameplayTag.h"

namespace Engine {
    DECLARE_GAMEPLAY_TAG(TAG_Ability_Attack_Melee);
    DECLARE_GAMEPLAY_TAG(TAG_Ability_Death);
    DECLARE_GAMEPLAY_TAG(TAG_State_Attacking);
    DECLARE_GAMEPLAY_TAG(TAG_State_AttackWindow);
    DECLARE_GAMEPLAY_TAG(TAG_State_Stunned);
    DECLARE_GAMEPLAY_TAG(TAG_State_Dead);
    DECLARE_GAMEPLAY_TAG(TAG_Cooldown_Attack_Slash);
    DECLARE_GAMEPLAY_TAG(TAG_Event_Attack_Start);
    DECLARE_GAMEPLAY_TAG(TAG_Event_Attack_Hit);
    DECLARE_GAMEPLAY_TAG(TAG_Event_Attack_End);
    DECLARE_GAMEPLAY_TAG(TAG_Event_Hit_Received);
    DECLARE_GAMEPLAY_TAG(TAG_Event_Death);
    DECLARE_GAMEPLAY_TAG(TAG_Data_Damage);
    DECLARE_GAMEPLAY_TAG(TAG_GameplayCue_Hit_Slash);
    DECLARE_GAMEPLAY_TAG(TAG_GameplayCue_Status_Stun);
    DECLARE_GAMEPLAY_TAG(TAG_Ability_Attack);
}
