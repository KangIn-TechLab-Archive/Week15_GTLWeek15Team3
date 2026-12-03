#ifdef _DEBUG

#include "Engine/AbilitySystem/FGameplayTagCountContainer.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include <cstdio>

namespace Engine {
    bool RunGameplayTagSelfTest() {
        const FGameplayTag Stun = TAG_State_Stunned;
        const FGameplayTag State = FGameplayTag::Find("State");
        FGameplayTagContainer Tags;
        Tags.AddTag(Stun);
        Tags.AddTag(Stun);
        if (!Stun.MatchesTag(State) || State.MatchesTag(Stun) || !Tags.HasTag(State) ||
            Tags.HasTagExact(State) || Tags.GetTags().size() != 1 || Tags.HasAny({}) || !Tags.HasAll({}) ||
            !FGameplayTag::Find("Event.Attack.Hit").IsValid() || FGameplayTag::Find("Foo").IsValid()) return false;

        FGameplayTagCountContainer Counts;
        Core::TArray<Int32> Edges, Changes;
        Counts.RegisterGameplayTagEvent(Stun, EGameplayTagEventType::NewOrRemoved)
            .Add([&](const FGameplayTag&, Int32 Count) { Edges.push_back(Count); });
        Counts.RegisterGameplayTagEvent(State, EGameplayTagEventType::AnyCountChange)
            .Add([&](const FGameplayTag&, Int32 Count) { Changes.push_back(Count); });
        Counts.UpdateTagCount(Stun, 1);
        Counts.UpdateTagCount(Stun, 1);
        Counts.UpdateTagCount(Stun, -1);
        if (!Counts.HasMatchingTag(Stun) || Counts.GetTagCount(State) != 1 ||
            Counts.GetExplicitTagCount(State) != 0) return false;
        Counts.UpdateTagCount(Stun, -1);
        if (Edges != Core::TArray<Int32>{1, 0} || Changes != Core::TArray<Int32>{1, 2, 1, 0}) return false;
        std::puts("[GAS] Tags PASS hierarchy, lookup, counts=1,2,1,0 edges=1,0");
        return true;
    }

    bool RunGASSelfTests() {
        return RunGameplayTagSelfTest();
    }
}

#endif
