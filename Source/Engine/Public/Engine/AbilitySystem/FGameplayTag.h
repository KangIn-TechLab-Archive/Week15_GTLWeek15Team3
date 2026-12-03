#pragma once

#include "Core/FName.h"

namespace Engine {
    struct FGameplayTag {
        FGameplayTag() = default;
        bool IsValid() const { return !mName.IsNone(); }
        bool MatchesTag(const FGameplayTag& Other) const;
        bool MatchesTagExact(const FGameplayTag& Other) const { return IsValid() && *this == Other; }
        FGameplayTag RequestDirectParent() const;
        const Core::FName& GetTagName() const { return mName; }
        static FGameplayTag Find(const Core::FString& Name);
        bool operator==(const FGameplayTag&) const = default;
    private:
        friend class FGameplayTagRegistry;
        explicit FGameplayTag(const Core::FName& Name) : mName{Name} {}
        Core::FName mName;
    };

    // Static storage only. Do not resolve a tag in a global initializer.
    struct FNativeGameplayTag {
        explicit FNativeGameplayTag(const char* Name);
        operator FGameplayTag() const;
        FNativeGameplayTag(const FNativeGameplayTag&) = delete;
    private:
        friend class FGameplayTagRegistry;
        const char* mName;
        FNativeGameplayTag* mNext;
    };
}

template<> struct std::hash<Engine::FGameplayTag> {
    size_t operator()(const Engine::FGameplayTag& Tag) const { return Tag.GetTagName().GetHash(); }
};

#define DECLARE_GAMEPLAY_TAG(Variable) extern Engine::FNativeGameplayTag Variable
#define DEFINE_GAMEPLAY_TAG(Variable, Text) Engine::FNativeGameplayTag Variable{Text}
