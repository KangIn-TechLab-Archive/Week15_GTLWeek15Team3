#pragma once

#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "GE_CharacterBase.generated.h"

namespace Engine {
    DECLARE_GAMEPLAY_TAG(TAG_Hunter_HitProtected);

    UCLASS()
    class GE_CharacterBase_DecreaseHealth : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_CharacterBase_DecreaseHealth();
    };

    UCLASS()
    class GE_CharacterBase_Init : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_CharacterBase_Init();
    };
}
