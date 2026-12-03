#include "Engine/AbilitySystem/FGameplayTagRegistry.h"

#include "Core/Log/Log.h"
#include <algorithm>
#include <cctype>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogTagRegistry, Log, All);

        FNativeGameplayTag*& Head() {
            static FNativeGameplayTag* First{};
            return First;
        }
    }

    FNativeGameplayTag::FNativeGameplayTag(const char* Name) : mName{Name}, mNext{Head()} {
        Head() = this;
    }

    FNativeGameplayTag::operator FGameplayTag() const {
        return mName ? FGameplayTag::Find(mName) : FGameplayTag{};
    }

    FGameplayTagRegistry& FGameplayTagRegistry::Get() {
        static FGameplayTagRegistry Registry;
        return Registry;
    }

    FGameplayTagRegistry::FGameplayTagRegistry() {
        for (auto* Node = Head(); Node; Node = Node->mNext) {
            Core::FString Name = Node->mName ? Node->mName : "";
            if (Name.empty() || Name.front() == '.' || Name.back() == '.' ||
                Name.find("..") != Name.npos ||
                std::ranges::any_of(Name, [](unsigned char C) { return std::isspace(C) != 0; })) {
                MACAW_LOG(LogTagRegistry, Error, "Invalid gameplay tag: {}", Name);
                continue;
            }
            Core::TArray<FGameplayTag> Parents;
            for (auto End = Name.find('.'); ; End = Name.find('.', End + 1)) {
                auto Prefix = Name.substr(0, End);
                Core::FName Key{Prefix};
                auto [It, Added] = mEntries.try_emplace(Key, FEntry{Prefix, Parents});
                if (!Added && It->second.Spelling != Prefix) {
                    MACAW_LOG(LogTagRegistry, Warning, "Gameplay tag case mismatch: {}", Prefix);
                }
                if (End == Name.npos) break;
                Parents.insert(Parents.begin(), FGameplayTag{Key});
            }
        }
    }

    FGameplayTag FGameplayTagRegistry::FindTag(const Core::FString& Name) const {
        auto It = mEntries.find(Core::FName{Name});
        return It == mEntries.end() ? FGameplayTag{} : FGameplayTag{It->first};
    }

    bool FGameplayTagRegistry::IsRegistered(const FGameplayTag& Tag) const {
        return mEntries.contains(Tag.GetTagName());
    }

    const Core::TArray<FGameplayTag>& FGameplayTagRegistry::GetParents(const FGameplayTag& Tag) const {
        static const Core::TArray<FGameplayTag> Empty;
        auto It = mEntries.find(Tag.GetTagName());
        return It == mEntries.end() ? Empty : It->second.Parents;
    }

    FGameplayTag FGameplayTagRegistry::GetDirectParent(const FGameplayTag& Tag) const {
        const auto& Parents = GetParents(Tag);
        return Parents.empty() ? FGameplayTag{} : Parents.front();
    }
}
