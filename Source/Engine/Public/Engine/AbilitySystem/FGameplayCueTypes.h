#pragma once

#include "Core/Math/FQuat.h"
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
        // 월드 공간의 파티클 방향. 회전이 필요 없는 기존 큐는 항등 회전 사용
        FQuat Rotation{};
    };

    struct FGameplayCueEffects {
        Core::FString ParticleTemplatePath;
        bool bAttachToTarget{};
        Core::FString SoundPath;
        float Volume{1.f};
        bool bLoopSound{};
    };
}
