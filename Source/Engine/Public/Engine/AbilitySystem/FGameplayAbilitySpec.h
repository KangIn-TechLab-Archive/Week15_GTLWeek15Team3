#pragma once

#include "Core/Types.h"
#include <memory>

namespace CoreUObject {
    class UClass;
}

namespace Engine {
    class UGameplayAbility;

    struct FGameplayAbilitySpecHandle {
        Uint64 mId{};
        bool IsValid() const { return mId != 0; }
        bool operator==(const FGameplayAbilitySpecHandle&) const = default;
        static FGameplayAbilitySpecHandle New();
    };

    struct FGameplayAbilitySpec {
        FGameplayAbilitySpecHandle Handle;
        const CoreUObject::UClass* AbilityClass{};
        std::unique_ptr<UGameplayAbility> Instance;
        float Level{1.f};
        bool bPendingRemove{};
    };
}
