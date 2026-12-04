#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/AbilitySystem/Examples/DemoPlayerLab.h"
#include "Engine/AbilitySystem/Examples/GC_Demo.h"

namespace Engine {
    void RegisterNativeGameplayCues(UGameplayCueManager& Manager) {
        Manager.RegisterBurst(GC_Demo_Hit_Slash::StaticClass());
        Manager.RegisterLooping(GC_Demo_Status_Stun::StaticClass());
        Manager.RegisterLooping(GC_Demo_Recovery::StaticClass());
    }
}
