#include "Engine/AbilitySystem/Examples/GC_Combat.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GC_Hit_Slash::GC_Hit_Slash() {
        GameplayCueTag = TAG_GameplayCue_Hit_Slash;
        BurstEffects.ParticleTemplatePath = "Particles/P_HitSlash.masset";
        BurstEffects.SoundPath = "Audio/HitSlash.wav";
    }

    GC_Status_Stun::GC_Status_Stun() {
        GameplayCueTag = TAG_GameplayCue_Status_Stun;
        LoopingEffects.ParticleTemplatePath = "Particles/P_Stun.masset";
        LoopingEffects.bAttachToTarget = true;
    }
}
