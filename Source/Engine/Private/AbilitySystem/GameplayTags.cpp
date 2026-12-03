#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    DEFINE_GAMEPLAY_TAG(TAG_Ability_Attack_Melee, "Ability.Attack.Melee");
    DEFINE_GAMEPLAY_TAG(TAG_Ability_Death, "Ability.Death");
    DEFINE_GAMEPLAY_TAG(TAG_State_Attacking, "State.Attacking");
    DEFINE_GAMEPLAY_TAG(TAG_State_AttackWindow, "State.AttackWindow");
    DEFINE_GAMEPLAY_TAG(TAG_State_Stunned, "State.Stunned");
    DEFINE_GAMEPLAY_TAG(TAG_State_Dead, "State.Dead");
    DEFINE_GAMEPLAY_TAG(TAG_Cooldown_Attack_Slash, "Cooldown.Attack.Slash");
    DEFINE_GAMEPLAY_TAG(TAG_Event_Attack_Start, "Event.Attack.Start");
    DEFINE_GAMEPLAY_TAG(TAG_Event_Attack_Hit, "Event.Attack.Hit");
    DEFINE_GAMEPLAY_TAG(TAG_Event_Attack_End, "Event.Attack.End");
    DEFINE_GAMEPLAY_TAG(TAG_Event_Hit_Received, "Event.Hit.Received");
    DEFINE_GAMEPLAY_TAG(TAG_Event_Death, "Event.Death");
    DEFINE_GAMEPLAY_TAG(TAG_Data_Damage, "Data.Damage");
    DEFINE_GAMEPLAY_TAG(TAG_GameplayCue_Hit_Slash, "GameplayCue.Hit.Slash");
    DEFINE_GAMEPLAY_TAG(TAG_GameplayCue_Status_Stun, "GameplayCue.Status.Stun");
    DEFINE_GAMEPLAY_TAG(TAG_Ability_Attack, "Ability.Attack");
}
