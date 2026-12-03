#pragma once

#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "GC_Combat.generated.h"

namespace Engine {
    UCLASS()
    class GC_Hit_Slash : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_Hit_Slash();
    };

    UCLASS()
    class GC_Status_Stun : public AGameplayCueNotify_Looping {
        GENERATED_BODY()
    public:
        GC_Status_Stun();
    };
}
