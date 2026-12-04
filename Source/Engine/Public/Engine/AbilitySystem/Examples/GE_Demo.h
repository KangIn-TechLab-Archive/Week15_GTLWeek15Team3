#pragma once

#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "GE_Demo.generated.h"

namespace Engine {
    UCLASS()
    class GE_Demo_Damage : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Damage();
    };

    UCLASS()
    class GE_Demo_SlashCost : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_SlashCost();
    };

    UCLASS()
    class GE_Demo_SlashCooldown : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_SlashCooldown();
    };

    UCLASS()
    class GE_Demo_AttackWindow : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_AttackWindow();
    };

    UCLASS()
    class GE_Demo_Stun : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Stun();
    };

    UCLASS()
    class GE_Demo_PowerUp : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_PowerUp();
    };

    UCLASS()
    class GE_Demo_PowerMul : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_PowerMul();
    };
}
