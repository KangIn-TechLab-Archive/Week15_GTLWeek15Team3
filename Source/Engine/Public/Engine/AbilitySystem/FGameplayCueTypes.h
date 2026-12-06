#pragma once

#include "Engine/AbilitySystem/FActiveGameplayEffect.h"

namespace Engine {
    enum class EGameplayCueEvent : Uint8 { OnActive, WhileActive, Executed, Removed };

    struct FGameplayCueParameters {
        FVector Location{};
        bool bHasLocation{};
        float RawMagnitude{};
        CoreUObject::TObjectRef<AActor> Instigator, EffectCauser;
        FActiveGameplayEffectHandle EffectHandle;
        Int32 Variant = 0;
        Core::FString SoundAsset;
        float SoundVolume = 0.35f;
    };

    struct FGameplayCueEffects {
        Core::FString ParticleTemplatePath;
        bool bAttachToTarget{};
        Core::FString SoundPath;
        float Volume{1.f};
        bool bLoopSound{};
    };
}
