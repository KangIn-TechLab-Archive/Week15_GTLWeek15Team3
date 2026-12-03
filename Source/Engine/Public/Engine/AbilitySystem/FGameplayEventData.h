#pragma once

#include "CoreUObject/TDelegate.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AbilitySystem/FGameplayTag.h"

namespace Engine {
    class AActor;

    struct FGameplayEventData {
        FGameplayTag EventTag;
        CoreUObject::TObjectRef<AActor> Instigator, Target;
        float EventMagnitude{};
    };
    using FOnGameplayEvent = CoreUObject::TDelegate<const FGameplayEventData&>;

    bool SendGameplayEventToActor(AActor* Actor, const FGameplayTag& Tag, FGameplayEventData Payload);
}
