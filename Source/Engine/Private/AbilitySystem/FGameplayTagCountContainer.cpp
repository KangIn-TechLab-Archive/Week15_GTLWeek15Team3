#include "Engine/AbilitySystem/FGameplayTagCountContainer.h"

#include "Core/Log/Log.h"
#include "Engine/AbilitySystem/FGameplayTagRegistry.h"

#include <algorithm>
#include <limits>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogTagCount, Log, All);
    }

    void FGameplayTagCountContainer::UpdateTagCount(const FGameplayTag& Tag, Int32 Delta) {
        FGameplayTagContainer Tags;
        Tags.AddTag(Tag);
        UpdateTagCount(Tags, Delta);
    }

    void FGameplayTagCountContainer::UpdateTagCount(const FGameplayTagContainer& Tags, Int32 Delta) {
        UpdateTagCountDeferred(Tags, Delta);
        BroadcastPendingEvents();
    }

    void FGameplayTagCountContainer::UpdateTagCountDeferred(const FGameplayTagContainer& Tags, Int32 Delta) {
        if (Delta == 0) {
            return;
        }

        // 부모를 공유하는 태그는 첫 값과 최종 값만 한 번 알린다.
        Core::TArray<FGameplayTag> Order;
        std::unordered_map<FGameplayTag, Int32> Previous;
        const auto Adjust = [&](const FGameplayTag& Tag, Int32 Amount) {
            auto& Counts = mCounts[Tag];
            if (Previous.emplace(Tag, Counts.Total).second) {
                Order.push_back(Tag);
            }
            Counts.Total += Amount;
            if (Counts.Total == 0) {
                mCounts.erase(Tag);
            }
        };

        for (const auto& Tag : Tags.GetTags()) {
            if (!Tag.IsValid()) {
                continue;
            }
            const auto& Parents = FGameplayTagRegistry::Get().GetParents(Tag);
            // 자손을 포함한 최상위 태그가 가장 큰 집계값을 갖는다.
            const auto& Root = Parents.empty() ? Tag : Parents.back();
            const Int32 Amount = std::clamp(Delta, -GetExplicitTagCount(Tag),
                std::numeric_limits<Int32>::max() - GetTagCount(Root));
            if (Amount != Delta) {
                MACAW_LOG(LogTagCount, Error, "Tag count out of range for '{}': requested {}, applied {}.",
                    Tag.GetTagName().ToString(), Delta, Amount);
            }
            if (Amount == 0) {
                continue;
            }
            mCounts[Tag].Explicit += Amount;
            Adjust(Tag, Amount);
            for (const auto& Parent : Parents) {
                Adjust(Parent, Amount);
            }
        }

        for (const auto& Tag : Order) {
            const Int32 Count = GetTagCount(Tag);
            const auto Queue = [&](const FEvents& Events) {
                const auto It = Events.find(Tag);
                if (It != Events.end()) {
                    mPending.push_back({It->second.get(), Tag, Count});
                }
            };
            if (Previous.at(Tag) == 0 || Count == 0) {
                Queue(mPresenceEvents);
            }
            Queue(mCountEvents);
        }
    }

    void FGameplayTagCountContainer::BroadcastPendingEvents() {
        if (mBroadcasting) {
            return;
        }
        mBroadcasting = true;
        // 콜백에서 추가한 알림은 기존 알림 뒤에 전달한다.
        while (!mPending.empty()) {
            const FNotification Event = mPending.front();
            mPending.pop_front();
            Event.Delegate->Broadcast(Event.Tag, Event.Count);
        }
        mBroadcasting = false;
    }

    Int32 FGameplayTagCountContainer::GetTagCount(const FGameplayTag& Tag) const {
        const auto It = mCounts.find(Tag);
        return It == mCounts.end() ? 0 : It->second.Total;
    }

    Int32 FGameplayTagCountContainer::GetExplicitTagCount(const FGameplayTag& Tag) const {
        const auto It = mCounts.find(Tag);
        return It == mCounts.end() ? 0 : It->second.Explicit;
    }

    bool FGameplayTagCountContainer::HasMatchingTag(const FGameplayTag& Tag) const {
        return GetTagCount(Tag) > 0;
    }

    bool FGameplayTagCountContainer::HasAnyMatchingTags(const FGameplayTagContainer& Tags) const {
        return std::ranges::any_of(Tags.GetTags(), [this](const auto& Tag) { return HasMatchingTag(Tag); });
    }

    bool FGameplayTagCountContainer::HasAllMatchingTags(const FGameplayTagContainer& Tags) const {
        return std::ranges::all_of(Tags.GetTags(), [this](const auto& Tag) { return HasMatchingTag(Tag); });
    }

    FOnGameplayTagCountChanged& FGameplayTagCountContainer::RegisterGameplayTagEvent(
        const FGameplayTag& Tag, EGameplayTagEventType Type) {
        auto& Events = Type == EGameplayTagEventType::NewOrRemoved ? mPresenceEvents : mCountEvents;
        auto& Delegate = Events[Tag];
        if (!Delegate) {
            Delegate = std::make_unique<FOnGameplayTagCountChanged>();
        }
        return *Delegate;
    }

    void FGameplayTagCountContainer::Reset() {
        mCounts.clear();
        mPending.clear();
        // 방송 중인 델리게이트와 구독 해제용 참조가 유효하도록 주소는 유지한다.
        for (auto* Events : {&mPresenceEvents, &mCountEvents}) {
            for (auto& [Tag, Delegate] : *Events) {
                Delegate->Clear();
            }
        }
    }
}
