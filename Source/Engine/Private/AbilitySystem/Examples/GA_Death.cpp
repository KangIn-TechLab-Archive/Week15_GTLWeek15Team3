#include "Engine/AbilitySystem/Examples/GA_Death.h"

#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GA_Death::GA_Death() {
        AbilityTags.AddTag(TAG_Ability_Death);
        AbilityTriggers.push_back(TAG_Event_Death);
        ActivationOwnedTags.AddTag(TAG_State_Dead);
        CancelAbilitiesWithTag.AddTag(TAG_Ability_Attack);
    }

    void GA_Death::ActivateAbility(const FGameplayEventData*) {
        // Remain active: the ASC owns State.Dead until this ability ends.
    }
}
