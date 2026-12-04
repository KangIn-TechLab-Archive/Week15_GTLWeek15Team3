#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/AbilitySystem/Examples/DemoPlayerLab.h"
#include "Engine/AbilitySystem/Examples/GC_Demo.h"
#include "Engine/AbilitySystem/HunterEffects.h"

namespace Engine {
    void RegisterNativeGameplayCues(UGameplayCueManager& Manager) {
        Manager.RegisterBurst(GC_Demo_Hit_Slash::StaticClass());
        Manager.RegisterLooping(GC_Demo_Status_Stun::StaticClass());
        Manager.RegisterLooping(GC_Demo_Recovery::StaticClass());
        Manager.RegisterBurst(GC_HunterSwing::StaticClass());
        Manager.RegisterBurst(GC_HunterSpiritSwing::StaticClass());
        Manager.RegisterBurst(GC_HunterSheathe::StaticClass());
        Manager.RegisterBurst(GC_HunterContact::StaticClass());
        Manager.RegisterBurst(GC_HunterCounter::StaticClass());
        Manager.RegisterBurst(GC_HunterGlint::StaticClass());
    }
}
