#ifdef _DEBUG

#include "Engine/AbilitySystem/FGameplayTagCountContainer.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"
#include "Engine/AbilitySystem/Examples/GE_Combat.h"
#include "Engine/AActor.h"
#include "Engine/FWorldContext.h"
#include "Engine/UWorld.h"
#include <cmath>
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

    static bool CheckAggregation() {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC && World->BeginPlay());
        const auto Power = UCombatAttributeSet::GetAttackPowerAttribute();
        ASC->SetNumericAttributeBase(Power, 100);
        auto Matches = [&](float Expected) {
            return ASC->GetNumericAttribute(Power) == Expected && ASC->GetNumericAttributeBase(Power) == 100;
        };
        const auto Add = ASC->ApplyGameplayEffectSpecToSelf(ASC->MakeOutgoingSpec(GE_PowerUp::StaticClass()));
        const auto Mul = ASC->MakeOutgoingSpec(GE_PowerMul::StaticClass());
        const auto First = ASC->ApplyGameplayEffectSpecToSelf(Mul);
        const auto Second = ASC->ApplyGameplayEffectSpecToSelf(Mul);
        GAS_CHECK(Add.IsValid() && First.IsValid() && Second.IsValid() && First != Second);
        GAS_CHECK(Matches(220));
        GAS_CHECK(ASC->RemoveActiveGameplayEffect(Add) && Matches(200));
        GAS_CHECK(ASC->RemoveActiveGameplayEffect(First) && Matches(150));
        GAS_CHECK(ASC->RemoveActiveGameplayEffect(Second) && Matches(100));
        GAS_CHECK(!ASC->RemoveActiveGameplayEffect(Second));
        World->EndPlay();
        std::puts("[GAS] T6 PASS Current=220->200->150->100, Base=100");
        return true;
    }

    static bool CheckEffectClock(int Hz) {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC && World->BeginPlay());
        const auto Dt = Core::FTime::FromBase(1.f / static_cast<float>(Hz));
        World->Tick(Dt); // Start the cooldown at a nonzero game time.
        const auto Cooldown = ASC->MakeOutgoingSpec(GE_SlashCooldown::StaticClass());
        GAS_CHECK(ASC->ApplyGameplayEffectSpecToSelf(Cooldown).IsValid());
        const auto& Tags = Cooldown.Def->GrantedTags;
        GAS_CHECK(std::abs(ASC->GetCooldownTimeRemaining(Tags) - 3.f) < 1e-4f);
        for (int Frame = 0; Frame < Hz * 2; ++Frame) World->Tick(Dt);
        const float Remaining = ASC->GetCooldownTimeRemaining(Tags);
        GAS_CHECK(std::abs(Remaining - 1.f) < 1e-4f);
        GAS_CHECK(World->SetPaused(true));
        World->Tick(Core::FTime::FromBase(1.f));
        GAS_CHECK(ASC->GetCooldownTimeRemaining(Tags) == Remaining);
        GAS_CHECK(World->Step(Core::FTime::FromBase(1.f)));
        // Check the tag before querying remaining time: Step itself must expire the GE.
        GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Cooldown_Attack_Slash));
        GAS_CHECK(ASC->GetCooldownTimeRemaining(Tags) == 0.f);
        World->EndPlay();
        std::printf("[GAS] T7 PASS dt=1/%d start=3 paused=%f Step=0\n", Hz, Remaining);
        return true;
    }

    static bool CheckEffectPolicies() {
        // Both definitions outlive the world, including on a failed check.
        UGameplayEffect Stacked, Periodic;
        Stacked.DurationPolicy = EGameplayEffectDurationType::Infinite;
        Stacked.StackingType = EGameplayEffectStackingType::AggregateByTarget;
        Stacked.StackLimitCount = 2;
        Stacked.GrantedTags.AddTag(TAG_State_Stunned);
        Stacked.Modifiers.push_back({UCombatAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::AddBase,
                                     FGameplayEffectMagnitude::Constant(5)});
        Periodic.DurationPolicy = EGameplayEffectDurationType::HasDuration;
        Periodic.DurationMagnitude = FGameplayEffectMagnitude::Constant(1);
        Periodic.Period = 0.25f;
        Periodic.Modifiers.push_back({UCombatAttributeSet::GetHealthAttribute(), EGameplayModOp::AddBase,
                                      FGameplayEffectMagnitude::Constant(-1)});

        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC && World->BeginPlay());
        auto* Stats = ASC->GetAttributeSet<UCombatAttributeSet>();
        FGameplayEffectSpec Spec;
        Spec.Def = &Stacked;
        const auto Stack = ASC->ApplyGameplayEffectSpecToSelf(Spec);
        GAS_CHECK(Stack.IsValid());
        GAS_CHECK(ASC->ApplyGameplayEffectSpecToSelf(Spec) == Stack);
        GAS_CHECK(ASC->ApplyGameplayEffectSpecToSelf(Spec) == Stack);
        GAS_CHECK(Stats->GetAttackPower() == 30 && ASC->GetTagCount(TAG_State_Stunned) == 1);
        GAS_CHECK(ASC->RemoveActiveGameplayEffect(Stack, 1));
        GAS_CHECK(Stats->GetAttackPower() == 25 && ASC->GetTagCount(TAG_State_Stunned) == 1);

        Spec.Def = &Periodic;
        const auto Dot = ASC->ApplyGameplayEffectSpecToSelf(Spec);
        GAS_CHECK(Dot.IsValid() && Stats->GetHealth() == 99);
        World->Tick(Core::FTime::FromBase(1.f)); // Catch up at 0.25, 0.5 and 0.75, never at expiry.
        GAS_CHECK(Stats->GetHealth() == 96 && !ASC->RemoveActiveGameplayEffect(Dot));
        GAS_CHECK(Stats->GetAttackPower() == 25 && ASC->RemoveActiveGameplayEffect(Stack));
        GAS_CHECK(Stats->GetAttackPower() == 20 && ASC->GetTagCount(TAG_State_Stunned) == 0);
        World->EndPlay();
        std::puts("[GAS] GE PASS stack cap=2 partial removal, Infinite, periodic HP=99->96");
        return true;
    }

    bool RunGASSelfTests() {
        return RunGameplayTagSelfTest() && CheckInstant() && CheckInstant() &&
               CheckAggregation() && CheckEffectClock(60) && CheckEffectClock(64) && CheckEffectPolicies();
    }
}

#endif
