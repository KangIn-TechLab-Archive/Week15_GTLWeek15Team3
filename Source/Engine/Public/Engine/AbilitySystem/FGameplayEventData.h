#pragma once

#include "Core/Math/FVector.h"
#include "CoreUObject/TDelegate.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AbilitySystem/FGameplayTag.h"

namespace Engine {
    class AActor;

    struct FGameplayEventData {
        FGameplayTag EventTag;
        CoreUObject::TObjectRef<AActor> Instigator, Target;
        float EventMagnitude{};
        // Optional activation context. Never retained across requests.
        Int32 Variant{};
        FVector Direction{};
        FGameplayTag SourceAbilityTag;
        Uint64 HitWindowId = 0;
        Core::FString HitComponentName;
    };
    using FOnGameplayEvent = CoreUObject::TDelegate<const FGameplayEventData&>;

    bool SendGameplayEventToActor(AActor* Actor, const FGameplayTag& Tag, FGameplayEventData Payload);
}
