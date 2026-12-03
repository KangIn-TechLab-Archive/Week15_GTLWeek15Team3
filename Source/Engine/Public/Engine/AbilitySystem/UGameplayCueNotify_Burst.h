#pragma once

#include "CoreUObject/UObject.h"
#include "Engine/AbilitySystem/FGameplayCueTypes.h"
#include "UGameplayCueNotify_Burst.generated.h"

namespace Engine {
    // One shared, stateless handler per class.
    UCLASS(Abstract)
    class UGameplayCueNotify_Burst : public CoreUObject::UObject {
        GENERATED_BODY()
    public:
        FGameplayTag GameplayCueTag;
        FGameplayCueEffects BurstEffects;
        virtual void OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const;
    };
}
