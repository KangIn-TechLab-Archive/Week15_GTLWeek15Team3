#pragma once

#include "Engine/AbilitySystem/FGameplayTag.h"

namespace Engine {
    class FGameplayTagCountContainer;

    class FGameplayTagContainer {
    public:
        bool HasTag(const FGameplayTag& Tag) const;
        bool HasTagExact(const FGameplayTag& Tag) const;
        bool HasAny(const FGameplayTagContainer& Other) const;
        bool HasAnyExact(const FGameplayTagContainer& Other) const;
        bool HasAll(const FGameplayTagContainer& Other) const;
        bool HasAllExact(const FGameplayTagContainer& Other) const;
        void AddTag(const FGameplayTag& Tag);
        bool RemoveTag(const FGameplayTag& Tag);
        bool IsEmpty() const { return mTags.empty(); }
        const Core::TArray<FGameplayTag>& GetTags() const { return mTags; }
    private:
        Core::TArray<FGameplayTag> mTags;
    };

    struct FGameplayTagRequirements {
        FGameplayTagContainer RequireTags, IgnoreTags;
        bool RequirementsMet(const FGameplayTagCountContainer& Owned) const;
        bool IsEmpty() const { return RequireTags.IsEmpty() && IgnoreTags.IsEmpty(); }
    };
}
