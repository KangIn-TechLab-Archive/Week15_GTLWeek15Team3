#pragma once

#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "GE_CharacterBase.generated.h"

namespace Engine {
    DECLARE_GAMEPLAY_TAG(TAG_Hunter_HitProtected);
    DECLARE_GAMEPLAY_TAG(TAG_Data_Healing);

    UCLASS()
    class GE_CharacterBase_DecreaseHealth : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_CharacterBase_DecreaseHealth();
    };

    UCLASS()
    class GE_CharacterBase_IncreaseHealth : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_CharacterBase_IncreaseHealth();
    };

    UCLASS()
    class GE_CharacterBase_Bleed : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_CharacterBase_Bleed();
    };

    UCLASS()
    class GE_CharacterBase_BleedDamage : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_CharacterBase_BleedDamage();
    };

    UCLASS()
    class GE_CharacterBase_Init : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_CharacterBase_Init();
    };
}
