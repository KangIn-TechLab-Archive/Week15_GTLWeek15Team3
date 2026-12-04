#pragma once

#include "Engine/AbilitySystem/FGameplayEffectSpec.h"

namespace Engine {
    struct FActiveGameplayEffectHandle {
        Uint64 mId{};
        bool IsValid() const { return mId != 0; }
        bool operator==(const FActiveGameplayEffectHandle&) const = default;
        static FActiveGameplayEffectHandle New();
    };

    struct FActiveGameplayEffect {
        static constexpr float TimeEpsilon = 1e-4f;

        FActiveGameplayEffectHandle Handle;
        FGameplayEffectSpec Spec;
        float StartTime{};
        float Duration{-1.0f};
        float NextPeriodTime{};
        Int32 StackCount{1};
        bool bPendingRemove{};
        bool bAbilityCooldown{};

        float GetEndTime() const;
        bool IsExpired(float Now) const;
    };
}
