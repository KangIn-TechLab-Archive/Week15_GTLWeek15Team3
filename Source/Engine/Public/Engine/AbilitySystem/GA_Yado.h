#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Yado.generated.h"

namespace Engine {
    UCLASS(Abstract)
    class GA_HunterMove : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_HunterMove();
        EAbilityActivationResult CanActivateAbility() const override;
        void ActivateAbility(const FGameplayEventData*) override;
        void OnEndAbility(bool Cancelled) override;
    };
    UCLASS()
    class GA_Yado final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_Yado();
    };
    UCLASS()
    class GA_Graji final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_Graji();
    };
}
