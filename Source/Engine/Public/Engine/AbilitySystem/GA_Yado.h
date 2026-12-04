#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Yado.generated.h"

namespace Engine {
    UCLASS()
    class GA_Yado final : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_Yado();
        EAbilityActivationResult CanActivateAbility() const override;
        void ActivateAbility(const FGameplayEventData*) override;
        void OnEndAbility(bool Cancelled) override;
    };
}
