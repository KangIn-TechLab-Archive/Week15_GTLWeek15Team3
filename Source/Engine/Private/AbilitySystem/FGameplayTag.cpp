#include "Engine/AbilitySystem/FGameplayTagRegistry.h"

#include <algorithm>

namespace Engine {
    FGameplayTag FGameplayTag::Find(const Core::FString& Name) {
        return FGameplayTagRegistry::Get().FindTag(Name);
    }

    FGameplayTag FGameplayTag::RequestDirectParent() const {
        return FGameplayTagRegistry::Get().GetDirectParent(*this);
    }

    bool FGameplayTag::MatchesTag(const FGameplayTag& Other) const {
        if (!IsValid() || !Other.IsValid()) return false;
        if (*this == Other) return true;
        const auto& Parents = FGameplayTagRegistry::Get().GetParents(*this);
        return std::ranges::find(Parents, Other) != Parents.end();
    }
}
