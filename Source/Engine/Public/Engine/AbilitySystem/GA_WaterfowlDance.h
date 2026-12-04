#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_WaterfowlDance.generated.h"

namespace Engine {

    UCLASS()
    class GA_WaterfowlDance : public UGameplayAbility {
        GENERATED_BODY()

    public:
        GA_WaterfowlDance();
        EAbilityActivationResult CanActivateAbility() const override;
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    private:
        void OnDanceEnd(const FGameplayEventData&);

        float mReadyAt = 0.0f;
    };

}
