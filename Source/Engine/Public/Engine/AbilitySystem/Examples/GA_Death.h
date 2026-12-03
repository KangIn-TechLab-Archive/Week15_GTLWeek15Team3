#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Death.generated.h"

namespace Engine {
    UCLASS()
    class GA_Death : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_Death();
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;
    };
}
