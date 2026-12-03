#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/AbilitySystem/Examples/GC_Combat.h"

namespace Engine {
    void RegisterNativeGameplayCues(UGameplayCueManager& Manager) {
        Manager.RegisterBurst(GC_Hit_Slash::StaticClass());
        Manager.RegisterLooping(GC_Status_Stun::StaticClass());
    }
}
