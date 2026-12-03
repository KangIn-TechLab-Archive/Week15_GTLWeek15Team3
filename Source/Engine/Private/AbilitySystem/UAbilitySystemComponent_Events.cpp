#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

namespace Engine {
    FOnGameplayEvent& UAbilitySystemComponent::GetGameplayEventDelegate(const FGameplayTag& Tag) {
        auto& Delegate = mGameplayEventDelegates[Tag];
        if (!Delegate) Delegate = std::make_unique<FOnGameplayEvent>();
        return *Delegate;
    }
}
