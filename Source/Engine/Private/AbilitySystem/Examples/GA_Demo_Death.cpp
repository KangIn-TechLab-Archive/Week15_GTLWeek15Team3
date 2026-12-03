#include "Engine/AbilitySystem/Examples/GA_Demo_Death.h"

#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GA_Demo_Death::GA_Demo_Death() {
        AbilityTags.AddTag(TAG_Demo_Ability_Death);
        AbilityTriggers.push_back(TAG_Demo_Event_Death);
        ActivationOwnedTags.AddTag(TAG_Demo_State_Dead);
        CancelAbilitiesWithTag.AddTag(TAG_Demo_Ability_Attack);
    }

    void GA_Demo_Death::ActivateAbility(const FGameplayEventData*) {
        // Remain active: the ASC owns Demo.State.Dead until this ability ends.
    }
}
