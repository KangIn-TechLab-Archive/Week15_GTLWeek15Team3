#ifdef _DEBUG

#include "Engine/AbilitySystem/FGameplayTagCountContainer.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"
#include "Engine/AbilitySystem/Examples/GE_Combat.h"
#include "Engine/AActor.h"
#include "Engine/FWorldContext.h"
#include "Engine/UWorld.h"
#include <cstdio>

#define GAS_CHECK(Expr) do { if (!(Expr)) { std::printf("[GAS] FAIL %d: %s\n", __LINE__, #Expr); return false; } } while (false)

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

    static UAbilitySystemComponent* SpawnCombatant(UWorld* World) {
        auto* Actor = World->SpawnActor(AActor::StaticClass());
        if (!Actor || !Actor->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>())) return nullptr;
        auto* ASC = UAbilitySystemComponent::Find(Actor);
        if (!ASC || !ASC->InitAttributeSet<UCombatAttributeSet>()) return nullptr;
        return ASC;
    }

    static bool CheckInstant() {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        GAS_CHECK(World);
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC);
        auto* Stats = ASC->GetAttributeSet<UCombatAttributeSet>();
        const auto Health = UCombatAttributeSet::GetHealthAttribute();
        GAS_CHECK(Health.IsValid() && Health.GetName() == "Health");
        GAS_CHECK(Stats->DebugCheckHealthAddress());
        GAS_CHECK(Stats->GetAllAttributes().size() == 6);
        World->BeginPlay();
        GAS_CHECK(ASC->IsPlaying() && Stats->GetHealth() == 100);
        auto Damage = ASC->MakeOutgoingSpec(GE_Damage::StaticClass());
        bool Applied{};
        ASC->ApplyGameplayEffectSpecToSelf(Damage, &Applied);
        GAS_CHECK(!Applied && Stats->GetHealth() == 100);
        Damage.SetSetByCallerMagnitude(TAG_Data_Damage, 20);
        const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(Damage, &Applied);
        GAS_CHECK(Applied && !Handle.IsValid());
        GAS_CHECK(Stats->GetDamage() == 0 && Stats->GetHealth() == 80 && ASC->GetNumericAttributeBase(Health) == 80);
        World->EndPlay();
        std::puts("[GAS] PIE PASS Health address=member, attributes=6, missing value rejected, Base/Current=100->80");
        return true;
    }

    bool RunGASSelfTests() {
        return RunGameplayTagSelfTest() && CheckInstant() && CheckInstant();
    }
}

#endif
