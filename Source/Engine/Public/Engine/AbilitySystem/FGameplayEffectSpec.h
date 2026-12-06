#pragma once

#include "Core/Math/FVector.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AbilitySystem/UGameplayEffect.h"
#include <unordered_map>

namespace Engine {
    class AActor;

    struct FGameplayEffectSpec {
        const UGameplayEffect* Def{};
        float Level{1};
        CoreUObject::TObjectRef<AActor> Instigator, EffectCauser;
        std::unordered_map<Core::FName, float, Core::FNameHash> SetByCallerMagnitudes;
        FVector HitLocation{};
        bool bHasHitLocation{};
        Int32 StackCount = 1;

        void SetSetByCallerMagnitude(const FGameplayTag& Tag, float Value);
        bool IsValid() const;
    };
}
