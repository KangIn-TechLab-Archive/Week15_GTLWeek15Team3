#pragma once

#include "Engine/AActor.h"
#include "APlayerState.generated.h"

namespace Engine {
    class UAbilitySystemComponent;

    UCLASS()
    class APlayerState : public Engine::AActor {
        GENERATED_BODY()
    public:
        bool InitializeDefaultComponents() override;
        void BeginPlay() override;
        UAbilitySystemComponent* GetAbilitySystemComponent() const;
    };
}
