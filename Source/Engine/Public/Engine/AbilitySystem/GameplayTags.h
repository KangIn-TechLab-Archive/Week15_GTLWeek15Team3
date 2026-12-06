#pragma once

#include "Engine/AbilitySystem/FGameplayTag.h"

namespace Engine {
    DECLARE_GAMEPLAY_TAG(TAG_Data_Damage);
    DECLARE_GAMEPLAY_TAG(TAG_Data_MaxHealth);
    DECLARE_GAMEPLAY_TAG(TAG_State_Dead);
    DECLARE_GAMEPLAY_TAG(TAG_Event_Death);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Player);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Boss);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Monster);

    DECLARE_GAMEPLAY_TAG(TAG_Character_State_Attacking);
    DECLARE_GAMEPLAY_TAG(TAG_Character_State_Stunned);
    DECLARE_GAMEPLAY_TAG(TAG_Character_State_Dead);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Ability_Attack);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Ability_Attack_Melee);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Ability_Attack_WaterfowlDance);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Ability_Approach);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Approach_End);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_TurnInPlace_End);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_WaterfowlDance_End);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Attack_Start);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Attack_Hit);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Attack_HitWindow_Begin);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Attack_HitWindow_Tick);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Attack_HitWindow_End);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Attack_End);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Malenia_CombatSound);
    DECLARE_GAMEPLAY_TAG(TAG_GameplayCue_Malenia_CombatSound);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Grab_Check);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Grab_Lift);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Grab_Impact);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Grab_Release);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Attack_CheckCombo);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Backstep_End);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Ability_Dodge);
    DECLARE_GAMEPLAY_TAG(TAG_Character_State_Dodging);
    DECLARE_GAMEPLAY_TAG(TAG_Character_Event_Dodge_End);

    DECLARE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack_Melee);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Ability_Death);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_Attacking);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_AttackWindow);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_Stunned);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_Dead);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Cooldown_Attack_Slash);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_Start);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_Hit);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_End);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_Resolved);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Event_Hit_Received);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Event_Death);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Data_Damage);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_GameplayCue_Hit_Slash);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_GameplayCue_Status_Stun);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_Focus);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_Recovering);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_Sealed);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_State_Inspecting);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Ability_Recover);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Effect_Recovery);
    DECLARE_GAMEPLAY_TAG(TAG_Demo_GameplayCue_Recovery);
}
