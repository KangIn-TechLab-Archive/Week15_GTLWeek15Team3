#pragma once

#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "UCheckCharacterAttributeSet.generated.h"

namespace Engine {
    // Reflection fixture for GASChecks; not a gameplay loadout.
    UCLASS()
    class UCheckCharacterAttributeSet : public Engine::UCharacterBaseAttributeSet {
        GENERATED_BODY()

    public:
        ATTRIBUTE_ACCESSORS(UCheckCharacterAttributeSet, Groggy)

    private:
        UPROPERTY(Transient)
        FGameplayAttributeData mGroggy{0.f};
    };
}
