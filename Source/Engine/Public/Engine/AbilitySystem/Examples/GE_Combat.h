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

    UCLASS()
    class GE_SlashCooldown : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_SlashCooldown();
    };

    UCLASS()
    class GE_AttackWindow : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_AttackWindow();
    };

    UCLASS()
    class GE_Stun : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Stun();
    };

    UCLASS()
    class GE_PowerUp : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_PowerUp();
    };

    UCLASS()
    class GE_PowerMul : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_PowerMul();
    };
}
