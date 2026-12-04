#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Engine/AbilitySystem/UGameplayEffectExecutionCalculation.h"
#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "DemoPlayerLab.generated.h"

namespace Core { class FInput; }

namespace Engine {
    void LogDemoPlayerLabStats(UAbilitySystemComponent* ASC, const char* Phase);
    void SetupDemoPlayerLab(UAbilitySystemComponent& ASC);
    void InputDemoPlayerLab(UAbilitySystemComponent& ASC, const Core::FInput& Input);

    UCLASS()
    class GE_Demo_AddBase : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_AddBase();
    };

    UCLASS()
    class GE_Demo_MultiplyAdditive : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_MultiplyAdditive();
    };

    UCLASS()
    class GE_Demo_DivideAdditive : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_DivideAdditive();
    };

    UCLASS()
    class GE_Demo_MultiplyCompound : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_MultiplyCompound();
    };

    UCLASS()
    class GE_Demo_AddFinal : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_AddFinal();
    };

    UCLASS()
    class GE_Demo_Override : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Override();
    };

    UCLASS()
    class GE_Demo_Focus : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Focus();
    };

    UCLASS()
    class GE_Demo_Recovery : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Recovery();
    };

    UCLASS()
    class UDemoManaExecution : public UGameplayEffectExecutionCalculation {
        GENERATED_BODY()
    public:
        void Execute(const FGameplayEffectSpec&, UAbilitySystemComponent*,
                     UAbilitySystemComponent& Target, FOutput& Out) const override;
    };

    UCLASS()
    class GC_Demo_Recovery : public AGameplayCueNotify_Looping {
        GENERATED_BODY()
    public:
        GC_Demo_Recovery();
    };

    UCLASS()
    class GA_Demo_Recover : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_Demo_Recover();
        void ActivateAbility(const FGameplayEventData*) override;
    };
}
