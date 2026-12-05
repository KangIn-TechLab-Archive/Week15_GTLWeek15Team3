#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    DEFINE_GAMEPLAY_TAG(TAG_Data_Damage, "Data.Damage");
    DEFINE_GAMEPLAY_TAG(TAG_Data_MaxHealth, "Data.MaxHealth");
    DEFINE_GAMEPLAY_TAG(TAG_State_Dead, "State.Dead");
    DEFINE_GAMEPLAY_TAG(TAG_Event_Death, "Event.Death");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Player, "Character.Player");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Boss, "Character.Boss");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Monster, "Character.Monster");

    DEFINE_GAMEPLAY_TAG(TAG_Character_State_Attacking, "Character.State.Attacking");
    DEFINE_GAMEPLAY_TAG(TAG_Character_State_Stunned, "Character.State.Stunned");
    DEFINE_GAMEPLAY_TAG(TAG_Character_State_Dead, "Character.State.Dead");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Ability_Attack, "Character.Ability.Attack");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Ability_Attack_Melee, "Character.Ability.Attack.Melee");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Ability_Attack_WaterfowlDance, "Character.Ability.Attack.WaterfowlDance");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Ability_Approach, "Character.Ability.Approach");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Approach_End, "Character.Event.Approach.End");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_TurnInPlace_End, "Character.Event.TurnInPlace.End");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_WaterfowlDance_End, "Character.Event.WaterfowlDance.End");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Attack_Start, "Character.Event.Attack.Start");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Attack_Hit, "Character.Event.Attack.Hit");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Attack_HitWindow_Begin, "Character.Event.Attack.HitWindow.Begin");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Attack_HitWindow_Tick, "Character.Event.Attack.HitWindow.Tick");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Attack_HitWindow_End, "Character.Event.Attack.HitWindow.End");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Attack_End, "Character.Event.Attack.End");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Backstep_End, "Character.Event.Backstep.End");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Ability_Dodge, "Character.Ability.Dodge");
    DEFINE_GAMEPLAY_TAG(TAG_Character_State_Dodging, "Character.State.Dodging");
    DEFINE_GAMEPLAY_TAG(TAG_Character_Event_Dodge_End, "Character.Event.Dodge.End");

    DEFINE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack_Melee, "Demo.Ability.Attack.Melee");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Ability_Death, "Demo.Ability.Death");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_Attacking, "Demo.State.Attacking");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_AttackWindow, "Demo.State.AttackWindow");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_Stunned, "Demo.State.Stunned");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_Dead, "Demo.State.Dead");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Cooldown_Attack_Slash, "Demo.Cooldown.Attack.Slash");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_Start, "Demo.Event.Attack.Start");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_Hit, "Demo.Event.Attack.Hit");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_End, "Demo.Event.Attack.End");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Event_Attack_Resolved, "Demo.Event.Attack.Resolved");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Event_Hit_Received, "Demo.Event.Hit.Received");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Event_Death, "Demo.Event.Death");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Data_Damage, "Demo.Data.Damage");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_GameplayCue_Hit_Slash, "Demo.GameplayCue.Hit.Slash");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_GameplayCue_Status_Stun, "Demo.GameplayCue.Status.Stun");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack, "Demo.Ability.Attack");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_Focus, "Demo.State.Focus");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_Recovering, "Demo.State.Recovering");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_Sealed, "Demo.State.Sealed");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_State_Inspecting, "Demo.State.Inspecting");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Ability_Recover, "Demo.Ability.Recover");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Effect_Recovery, "Demo.Effect.Recovery");
    DEFINE_GAMEPLAY_TAG(TAG_Demo_GameplayCue_Recovery, "Demo.GameplayCue.Recovery");
}
