#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Demo_Death.generated.h"

namespace Engine {
    UCLASS()
    class GA_Demo_Death : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_Demo_Death();
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;
    };
}
