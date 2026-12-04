#include "Engine/AbilitySystem/FGameplayTagCountContainer.h"

#include <algorithm>

namespace Engine {
    bool FGameplayTagContainer::HasTag(const FGameplayTag& Tag) const {
        return std::ranges::any_of(mTags, [&](const auto& T) { return T.MatchesTag(Tag); });
    }

    bool FGameplayTagContainer::HasTagExact(const FGameplayTag& Tag) const {
        return std::ranges::find(mTags, Tag) != mTags.end();
    }

    bool FGameplayTagContainer::HasAny(const FGameplayTagContainer& Other) const {
        return std::ranges::any_of(Other.mTags, [&](const auto& T) { return HasTag(T); });
    }

    bool FGameplayTagContainer::HasAnyExact(const FGameplayTagContainer& Other) const {
        return std::ranges::any_of(Other.mTags, [&](const auto& T) { return HasTagExact(T); });
    }

    bool FGameplayTagContainer::HasAll(const FGameplayTagContainer& Other) const {
        return std::ranges::all_of(Other.mTags, [&](const auto& T) { return HasTag(T); });
    }

    bool FGameplayTagContainer::HasAllExact(const FGameplayTagContainer& Other) const {
        return std::ranges::all_of(Other.mTags, [&](const auto& T) { return HasTagExact(T); });
    }

    void FGameplayTagContainer::AddTag(const FGameplayTag& Tag) {
        if (Tag.IsValid() && !HasTagExact(Tag)) mTags.push_back(Tag);
    }

    bool FGameplayTagContainer::RemoveTag(const FGameplayTag& Tag) {
        return std::erase(mTags, FGameplayTag{Tag}) != 0;
    }

    bool FGameplayTagRequirements::RequirementsMet(const FGameplayTagCountContainer& Owned) const {
        return Owned.HasAllMatchingTags(RequireTags) && !Owned.HasAnyMatchingTags(IgnoreTags);
    }
}
