#include "Engine/AbilitySystem/Examples/GC_Demo.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GC_Demo_Hit_Slash::GC_Demo_Hit_Slash() {
        GameplayCueTag = TAG_Demo_GameplayCue_Hit_Slash;
        BurstEffects.ParticleTemplatePath = "Particles/P_HitSlash.masset";
        BurstEffects.SoundPath = "Audio/HitSlash.wav";
    }

    GC_Demo_Status_Stun::GC_Demo_Status_Stun() {
        GameplayCueTag = TAG_Demo_GameplayCue_Status_Stun;
        LoopingEffects.ParticleTemplatePath = "Particles/P_Stun.masset";
        LoopingEffects.bAttachToTarget = true;
    }
}
