#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Approach.generated.h"

namespace Engine {

    UCLASS()
    class GA_Approach : public UGameplayAbility {
        GENERATED_BODY()

    public:
        GA_Approach();
        EAbilityActivationResult CanActivateAbility() const override;
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    private:
        void OnApproachEnd(const FGameplayEventData&);
        float mReadyAt = 0.0f;
    };

}
