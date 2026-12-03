#pragma once

#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "GC_Demo.generated.h"

namespace Engine {
    UCLASS()
    class GC_Demo_Hit_Slash : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_Demo_Hit_Slash();
    };

    UCLASS()
    class GC_Demo_Status_Stun : public AGameplayCueNotify_Looping {
        GENERATED_BODY()
    public:
        GC_Demo_Status_Stun();
    };
}
