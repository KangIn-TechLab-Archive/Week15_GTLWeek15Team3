#pragma once

#include "Engine/AbilitySystem/FGameplayTag.h"

namespace Engine {
    class FGameplayTagRegistry {
    public:
        static FGameplayTagRegistry& Get();
        FGameplayTag FindTag(const Core::FString& Name) const;
        FGameplayTag GetDirectParent(const FGameplayTag& Tag) const;
        const Core::TArray<FGameplayTag>& GetParents(const FGameplayTag& Tag) const;
        bool IsRegistered(const FGameplayTag& Tag) const;
    private:
        FGameplayTagRegistry();
        struct FEntry {
            Core::FString Spelling;
            Core::TArray<FGameplayTag> Parents;
        };
        std::unordered_map<Core::FName, FEntry, Core::FNameHash> mEntries;
    };
}
