#pragma once

#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "GE_Combat.generated.h"

namespace Engine {
    UCLASS()
    class GE_Damage : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Damage();
    };

    UCLASS()
    class GE_SlashCost : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_SlashCost();
    };
}
