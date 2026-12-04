#pragma once

#include "Engine/AbilitySystem/FGameplayTagContainer.h"
#include "CoreUObject/TDelegate.h"

#include <deque>
#include <memory>
#include <unordered_map>

namespace Engine {
    enum class EGameplayTagEventType : Uint8 { NewOrRemoved, AnyCountChange };

    using FOnGameplayTagCountChanged = CoreUObject::TDelegate<const FGameplayTag&, Int32>;

    class FGameplayTagCountContainer {
    public:
        void UpdateTagCount(const FGameplayTag& Tag, Int32 Delta);
        void UpdateTagCount(const FGameplayTagContainer& Tags, Int32 Delta);
        bool HasMatchingTag(const FGameplayTag& Tag) const;
        bool HasAnyMatchingTags(const FGameplayTagContainer& Tags) const;
        bool HasAllMatchingTags(const FGameplayTagContainer& Tags) const;
        Int32 GetTagCount(const FGameplayTag& Tag) const;
        Int32 GetExplicitTagCount(const FGameplayTag& Tag) const;
        FOnGameplayTagCountChanged& RegisterGameplayTagEvent(const FGameplayTag& Tag, EGameplayTagEventType Type);
        void Reset();

        // ASC가 태그 외의 상태까지 바꾼 뒤 알림을 보낼 때 쓴다.
        void UpdateTagCountDeferred(const FGameplayTagContainer& Tags, Int32 Delta);
        void BroadcastPendingEvents();

    private:
        struct FCounts {
            Int32 Explicit{};
            Int32 Total{};
        };
        struct FNotification {
            FOnGameplayTagCountChanged* Delegate;
            FGameplayTag Tag;
            Int32 Count;
        };
        using FEvents = std::unordered_map<FGameplayTag, std::unique_ptr<FOnGameplayTagCountChanged>>;
        std::unordered_map<FGameplayTag, FCounts> mCounts;
        FEvents mPresenceEvents;
        FEvents mCountEvents;
        std::deque<FNotification> mPending;
        bool mBroadcasting{};
    };
}
