#ifdef _DEBUG

#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UBoxComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/AbilitySystem/GA_Yado.h"
#include "Engine/HunterVfx.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Engine/AbilitySystem/FGameplayTagCountContainer.h"
#include "Engine/AbilitySystem/FGameplayAbilitySpec.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"
#include "Engine/AbilitySystem/Examples/GE_Demo.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Asset/FAssetManager.h"
#include "Engine/APlayerStart.h"
#include "Engine/AHUD.h"
#include "Engine/FWorldHit.h"
#include "Engine/ATestCharacter.h"
#include "Engine/APlayerController.h"
#include "Engine/APlayerState.h"
#include "Engine/UGameInstance.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/HunterSound.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/AbilitySystem/GA_HunterStance.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/AbilitySystem/Examples/GA_Demo_MeleeSlash.h"
#include "Core/Input.h"
#include "Engine/AActor.h"
#include "Engine/Particles/ParticleAssets.h"
#include "Engine/FWorldContext.h"
#include "Engine/UWorld.h"
namespace Engine {
    bool RunLuaGASChecks();
    bool RunLuaHunterHUDCheck(UWorld& World, AActor& Pawn, bool CanWire, float ColorSeconds);
}
#include <cmath>
#include <cstdio>

#define GAS_CHECK(Expr) do { if (!(Expr)) { std::printf("[GAS] FAIL %d: %s\n", __LINE__, #Expr); return false; } } while (false)

namespace Engine {
    bool RunGameplayTagSelfTest() {
        const FGameplayTag Parent = TAG_Demo_Ability_Attack;
        const FGameplayTag Child = TAG_Demo_Ability_Attack_Melee;
        FGameplayTagContainer OnlyChild, OnlyParent;
        OnlyChild.AddTag(Child);
        OnlyParent.AddTag(Parent);
        if (!OnlyChild.HasTag(Parent) || OnlyParent.HasTag(Child) ||
            OnlyChild.HasTagExact(Parent) || !OnlyChild.HasTagExact(Child) ||
            !Child.MatchesTag(Parent) || Parent.MatchesTag(Child) ||
            Child.MatchesTagExact(Parent)) return false;
        std::puts("[GAS] Demo tags PASS child matches parent, reverse and exact parent rejected");
        const FGameplayTag Stun = TAG_Demo_State_Stunned;
        const FGameplayTag State = FGameplayTag::Find("Demo.State");
        FGameplayTagContainer Tags;
        Tags.AddTag(Stun);
        Tags.AddTag(Stun);
        if (!Stun.MatchesTag(State) || State.MatchesTag(Stun) || !Tags.HasTag(State) ||
            Tags.HasTagExact(State) || Tags.GetTags().size() != 1 || Tags.HasAny({}) || !Tags.HasAll({}) ||
            !FGameplayTag::Find("Demo.Event.Attack.Hit").IsValid() || FGameplayTag::Find("Foo").IsValid()) return false;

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
        if (!ASC || !ASC->InitAttributeSet<UDemoAttributeSet>()) return nullptr;
        return ASC;
    }

    class UCheckAttributeChanges final : public UDemoAttributeSet {
    public:
        using ReflectionOwner = UCheckAttributeChanges;
        static CoreUObject::UClass* StaticClass() {
            static CoreUObject::UClass Class{"UCheckAttributeChanges", sizeof(UCheckAttributeChanges),
                UDemoAttributeSet::StaticClass(), []() -> std::unique_ptr<CoreUObject::UObject> {
                    return std::make_unique<UCheckAttributeChanges>();
                }};
            return &Class;
        }
        CoreUObject::UClass* GetClass() const override { return StaticClass(); }
        mutable int BaseCalls{};
        int CurrentCalls{};
        mutable float PreviousBase{}, NewBase{};
        void PreAttributeChange(const FGameplayAttribute& Attr, float& Value) override {
            UDemoAttributeSet::PreAttributeChange(Attr, Value);
            if (Attr == GetAttackPowerAttribute() && Value > 25.f) Value = 25.f;
        }
        void PostAttributeBaseChange(const FGameplayAttribute& Attr, float Old, float Value) const override {
            if (Attr == GetAttackPowerAttribute()) {
                ++BaseCalls;
                PreviousBase = Old;
                NewBase = Value;
            }
        }
        void PostAttributeChange(const FGameplayAttribute& Attr, float, float) override {
            if (Attr == GetAttackPowerAttribute()) ++CurrentCalls;
        }
    };

    static bool CheckAttributeChanges() {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        GAS_CHECK(World);
        auto* Actor = World->SpawnActor(AActor::StaticClass());
        GAS_CHECK(Actor && Actor->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));
        auto* ASC = UAbilitySystemComponent::Find(Actor);
        GAS_CHECK(ASC);
        auto* Stats = ASC->InitAttributeSet<UCheckAttributeChanges>();
        GAS_CHECK(Stats && World->BeginPlay());
        const auto Buff = ASC->ApplyGameplayEffectSpecToSelf(ASC->MakeOutgoingSpec(GE_Demo_PowerUp::StaticClass()));
        GAS_CHECK(Buff.IsValid() && Stats->GetAttackPower() == 25 && Stats->BaseCalls == 0 && Stats->CurrentCalls == 1);
        Stats->SetAttackPower(22);
        GAS_CHECK(Stats->PreviousBase == 20 && Stats->NewBase == 22 && Stats->GetAttackPower() == 25);
        Stats->SetAttackPower(22);
        GAS_CHECK(Stats->BaseCalls == 1 && Stats->CurrentCalls == 1);
        ASC->RemoveActiveGameplayEffect(Buff);
        GAS_CHECK(Stats->GetAttackPower() == 22 && Stats->BaseCalls == 1 && Stats->CurrentCalls == 2);
        Stats->SetAttackPower(18);
        GAS_CHECK(Stats->GetAttackPower() == 18 && Stats->BaseCalls == 2 && Stats->CurrentCalls == 3);
        World->EndPlay();
        std::puts("[GAS] Attribute callbacks PASS current-only, base-only, unchanged, both");
        return true;
    }

    static bool CheckInstant() {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        GAS_CHECK(World);
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC);
        auto* Stats = ASC->GetAttributeSet<UDemoAttributeSet>();
        const auto Health = UDemoAttributeSet::GetHealthAttribute();
        GAS_CHECK(Health.IsValid() && Health.GetName() == "Health");
        GAS_CHECK(Stats->DebugCheckHealthAddress());
        GAS_CHECK(Stats->GetAllAttributes().size() == 6);
        World->BeginPlay();
        GAS_CHECK(ASC->IsPlaying() && Stats->GetHealth() == 100);
        auto Damage = ASC->MakeOutgoingSpec(GE_Demo_Damage::StaticClass());
        bool Applied{};
        ASC->ApplyGameplayEffectSpecToSelf(Damage, &Applied);
        GAS_CHECK(!Applied && Stats->GetHealth() == 100);
        Damage.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, 20);
        const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(Damage, &Applied);
        GAS_CHECK(Applied && !Handle.IsValid());
        GAS_CHECK(Stats->GetDamage() == 0 && Stats->GetHealth() == 80 && ASC->GetNumericAttributeBase(Health) == 80);
        World->EndPlay();
        std::puts("[GAS] PIE PASS Health address=member, attributes=6, missing value rejected, Base/Current=100->80");
        return true;
    }

    static bool CheckCharacterBase() {
        UGameplayEffect Bonus;
        Bonus.DurationPolicy = EGameplayEffectDurationType::Infinite;
        const auto Health = UCharacterBaseAttributeSet::GetHealthAttribute();
        int Deaths = 0;
        bool DeadAtEvent = false;
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* Actor = World->SpawnActor(AActor::StaticClass());
        GAS_CHECK(Actor && Actor->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));
        auto* ASC = UAbilitySystemComponent::Find(Actor);
        GAS_CHECK(ASC && World->BeginPlay());
        auto* Stats = ASC->InitAttributeSet<UCharacterBaseAttributeSet>();
        GAS_CHECK(Stats);
        ASC->AddLooseGameplayTag(TAG_Character_Boss);
        Stats->SetMaxHealth(50.f);
        Stats->SetHealth(35.f);
        auto Init = ASC->MakeOutgoingSpec(GE_CharacterBase_Init::StaticClass());
        bool Applied = true;
        ASC->ApplyGameplayEffectSpecToSelf(Init, &Applied);
        GAS_CHECK(!Applied && Stats->GetHealth() == 35.f && Stats->GetMaxHealth() == 50.f);
        Init.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 100.f);
        ASC->ApplyGameplayEffectSpecToSelf(Init, &Applied);
        GAS_CHECK(Applied);
        GAS_CHECK(Stats->GetMaxHealth() == 100.f && ASC->GetNumericAttributeBase(Stats->GetMaxHealthAttribute()) == 100.f);
        GAS_CHECK(Stats->GetHealth() == 100.f && ASC->GetNumericAttributeBase(Health) == 100.f);
        auto Damage = ASC->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
        Damage.SetSetByCallerMagnitude(TAG_Data_Damage, 20.f);
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        GAS_CHECK(Stats->GetHealth() == 80.f && ASC->GetNumericAttributeBase(Health) == 80.f);
        GAS_CHECK(Stats->GetDamage() == 0.f);
        // Keep repeated-hit base checks independent of Hunter-specific damage handling.
        auto* Derived = World->SpawnActor(AActor::StaticClass());
        GAS_CHECK(Derived && Derived->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));
        auto* DerivedASC = UAbilitySystemComponent::Find(Derived);
        GAS_CHECK(DerivedASC && DerivedASC->IsPlaying());
        auto* Hunter = DerivedASC->InitAttributeSet<UHunterAttributeSet>();
        GAS_CHECK(Hunter);
        Hunter->SetStamina(7.f);
        DerivedASC->ApplyGameplayEffectSpecToSelf(Init);
        DerivedASC->ApplyGameplayEffectSpecToSelf(Damage);
        GAS_CHECK(Hunter->GetHealth() == 80.f && Hunter->GetStamina() == 7.f && Hunter->GetDamage() == 0.f);
        std::puts("[GAS] CharacterBase Init/Derived PASS Override 35->100->80 Stamina=7");

        auto Spec = ASC->MakeOutgoingSpec(GE_CharacterBase_Init::StaticClass());
        Spec.Def = &Bonus;
        for (auto Op : {EGameplayModOp::AddBase, EGameplayModOp::Override}) {
            Stats->SetHealth(0.f);
            Bonus.Modifiers.clear();
            Bonus.Modifiers.push_back({Health, Op, FGameplayEffectMagnitude::Constant(100.f)});
            const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
            GAS_CHECK(Handle.IsValid() && Stats->GetHealth() == 100.f);
            ASC->ApplyGameplayEffectSpecToSelf(Damage);
            GAS_CHECK(ASC->GetNumericAttributeBase(Health) == 0.f && Stats->GetHealth() == 100.f);
            ASC->RemoveActiveGameplayEffect(Handle);
            GAS_CHECK(Stats->GetHealth() == 0.f);
        }
        Stats->SetHealth(60.f);
        Bonus.Modifiers.clear();
        Bonus.Modifiers.push_back({Health, EGameplayModOp::AddBase, FGameplayEffectMagnitude::Constant(10.f)});
        const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
        GAS_CHECK(Handle.IsValid() && Stats->GetHealth() == 70.f);
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        GAS_CHECK(ASC->GetNumericAttributeBase(Health) == 40.f && Stats->GetHealth() == 50.f);
        ASC->RemoveActiveGameplayEffect(Handle);
        GAS_CHECK(Stats->GetHealth() == 40.f);
        std::puts("[GAS] CharacterBase Infinite PASS Add/Override 0/100; bonus Current 70->50->40");

        ASC->GetGameplayEventDelegate(TAG_Event_Death).Add([&, ASC](const FGameplayEventData& Event) {
            ++Deaths;
            DeadAtEvent = ASC->GetTagCount(TAG_State_Dead) == 1 && Event.EventMagnitude == 60.f;
        });
        Damage.SetSetByCallerMagnitude(TAG_Data_Damage, 60.f);
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        GAS_CHECK(Stats->GetHealth() == 0.f && Deaths == 1 && DeadAtEvent);
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        GAS_CHECK(Deaths == 1 && ASC->GetTagCount(TAG_State_Dead) == 1 && Stats->GetDamage() == 0.f);
        ASC->RemoveLooseGameplayTag(TAG_State_Dead);
        Init.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 1000.f);
        ASC->ApplyGameplayEffectSpecToSelf(Init, &Applied);
        GAS_CHECK(Applied && Stats->GetHealth() == 1000.f && Stats->GetMaxHealth() == 1000.f);
        GAS_CHECK(ASC->GetNumericAttributeBase(Health) == 1000.f && !ASC->HasMatchingGameplayTag(TAG_State_Dead));
        Damage.SetSetByCallerMagnitude(TAG_Data_Damage, 1000.f);
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        GAS_CHECK(Deaths == 2 && ASC->GetTagCount(TAG_State_Dead) == 1);
        World->EndPlay();
        std::puts("[GAS] CharacterBase Death PASS missing Init rejected, revive HP=1000 Death=2");
        return true;
    }

    static bool CheckDamageWithHealthModifier() {
        UGameplayEffect Bonus;
        Bonus.DurationPolicy = EGameplayEffectDurationType::Infinite;
        const auto Health = UDemoAttributeSet::GetHealthAttribute();
        Bonus.Modifiers.push_back({Health, EGameplayModOp::AddBase, FGameplayEffectMagnitude::Constant(10.f)});
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC && World->BeginPlay());
        ASC->SetNumericAttributeBase(Health, 60.f);
        auto Spec = ASC->MakeOutgoingSpec(GE_Demo_PowerUp::StaticClass());
        Spec.Def = &Bonus;
        const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
        GAS_CHECK(Handle.IsValid() && ASC->GetNumericAttribute(Health) == 70.f);
        auto Damage = ASC->MakeOutgoingSpec(GE_Demo_Damage::StaticClass());
        Damage.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, 20.f);
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        GAS_CHECK(ASC->GetNumericAttributeBase(Health) == 40.f && ASC->GetNumericAttribute(Health) == 50.f);
        ASC->RemoveActiveGameplayEffect(Handle);
        GAS_CHECK(ASC->GetNumericAttribute(Health) == 40.f);
        World->EndPlay();
        std::puts("[GAS] Health bonus PASS Base 60->40 Current 70->50->40");
        return true;
    }

    static bool CheckAggregation() {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC && World->BeginPlay());
        const auto Power = UDemoAttributeSet::GetAttackPowerAttribute();
        ASC->SetNumericAttributeBase(Power, 100);
        auto Matches = [&](float Expected) {
            return ASC->GetNumericAttribute(Power) == Expected && ASC->GetNumericAttributeBase(Power) == 100;
        };
        const auto Add = ASC->ApplyGameplayEffectSpecToSelf(ASC->MakeOutgoingSpec(GE_Demo_PowerUp::StaticClass()));
        const auto Mul = ASC->MakeOutgoingSpec(GE_Demo_PowerMul::StaticClass());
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
        const auto Cooldown = ASC->MakeOutgoingSpec(GE_Demo_SlashCooldown::StaticClass());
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
        GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Demo_Cooldown_Attack_Slash));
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
        Stacked.GrantedTags.AddTag(TAG_Demo_State_Stunned);
        Stacked.Modifiers.push_back({UDemoAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::AddBase,
                                     FGameplayEffectMagnitude::Constant(5)});
        Periodic.DurationPolicy = EGameplayEffectDurationType::HasDuration;
        Periodic.DurationMagnitude = FGameplayEffectMagnitude::Constant(1);
        Periodic.Period = 0.25f;
        Periodic.Modifiers.push_back({UDemoAttributeSet::GetHealthAttribute(), EGameplayModOp::AddBase,
                                      FGameplayEffectMagnitude::Constant(-1)});

        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* ASC = SpawnCombatant(World);
        GAS_CHECK(ASC && World->BeginPlay());
        auto* Stats = ASC->GetAttributeSet<UDemoAttributeSet>();
        FGameplayEffectSpec Spec;
        Spec.Def = &Stacked;
        const auto Stack = ASC->ApplyGameplayEffectSpecToSelf(Spec);
        GAS_CHECK(Stack.IsValid());
        GAS_CHECK(ASC->ApplyGameplayEffectSpecToSelf(Spec) == Stack);
        GAS_CHECK(ASC->ApplyGameplayEffectSpecToSelf(Spec) == Stack);
        GAS_CHECK(Stats->GetAttackPower() == 30 && ASC->GetTagCount(TAG_Demo_State_Stunned) == 1);
        GAS_CHECK(ASC->RemoveActiveGameplayEffect(Stack, 1));
        GAS_CHECK(Stats->GetAttackPower() == 25 && ASC->GetTagCount(TAG_Demo_State_Stunned) == 1);

        Spec.Def = &Periodic;
        const auto Dot = ASC->ApplyGameplayEffectSpecToSelf(Spec);
        GAS_CHECK(Dot.IsValid() && Stats->GetHealth() == 99);
        World->Tick(Core::FTime::FromBase(1.f)); // Catch up at 0.25, 0.5 and 0.75, never at expiry.
        GAS_CHECK(Stats->GetHealth() == 96 && !ASC->RemoveActiveGameplayEffect(Dot));
        GAS_CHECK(Stats->GetAttackPower() == 25 && ASC->RemoveActiveGameplayEffect(Stack));
        GAS_CHECK(Stats->GetAttackPower() == 20 && ASC->GetTagCount(TAG_Demo_State_Stunned) == 0);
        World->EndPlay();
        std::puts("[GAS] GE PASS stack cap=2 partial removal, Infinite, periodic HP=99->96");
        return true;
    }

    // Debug-only factory: exercises GiveAbility without registering a test
    // skill in production reflection or requiring any animation assets.
    class GA_CheckInstantSlash final : public UGameplayAbility {
    public:
        static CoreUObject::UClass* StaticClass() {
            static CoreUObject::UClass Class{"GA_CheckInstantSlash", sizeof(GA_CheckInstantSlash),
                UGameplayAbility::StaticClass(), []() -> std::unique_ptr<CoreUObject::UObject> {
                    return std::make_unique<GA_CheckInstantSlash>();
                }};
            return &Class;
        }
        CoreUObject::UClass* GetClass() const override { return StaticClass(); }

        GA_CheckInstantSlash() {
            AbilityTags.AddTag(TAG_Demo_Ability_Attack_Melee);
            ActivationBlockedTags.AddTag(TAG_Demo_State_Stunned);
            ActivationOwnedTags.AddTag(TAG_Demo_State_Attacking);
            BlockAbilitiesWithTag.AddTag(TAG_Demo_Ability_Attack);
            CostGameplayEffectClass = GE_Demo_SlashCost::StaticClass();
            CooldownGameplayEffectClass = GE_Demo_SlashCooldown::StaticClass();
        }

        CoreUObject::TObjectRef<UAbilitySystemComponent> Target;
        void ActivateAbility(const FGameplayEventData*) override {
            if (CommitAbility()) {
                auto* ASC = GetAbilitySystemComponent();
                auto Spec = MakeOutgoingGameplayEffectSpec(GE_Demo_Damage::StaticClass());
                Spec.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, ASC->GetAttributeSet<UDemoAttributeSet>()->GetAttackPower());
                ASC->ApplyGameplayEffectSpecToTarget(Spec, Target.Get());
            }
            EndAbility();
        }
    };

    static bool CheckAbility(int Hz) {
        using Result = EAbilityActivationResult;
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* ASC = SpawnCombatant(World);
        auto* Target = SpawnCombatant(World);
        GAS_CHECK(ASC && Target && World->BeginPlay());
        auto* Stats = ASC->GetAttributeSet<UDemoAttributeSet>();
        auto* Enemy = Target->GetAttributeSet<UDemoAttributeSet>();
        const auto Handle = ASC->GiveAbility(GA_CheckInstantSlash::StaticClass());
        GAS_CHECK(Handle.IsValid() && ASC->GiveAbility(GA_CheckInstantSlash::StaticClass()).mId == Handle.mId);
        auto* Spec = ASC->FindAbilitySpecFromHandle(Handle);
        GAS_CHECK(Spec && Spec->Instance);
        auto* Skill = static_cast<GA_CheckInstantSlash*>(Spec->Instance.get());
        Skill->Target = Target;

        ASC->AddLooseGameplayTag(TAG_Demo_State_Stunned);
        GAS_CHECK(ASC->TryActivateAbility(Handle) == Result::TagsBlocked);
        ASC->RemoveLooseGameplayTag(TAG_Demo_State_Stunned);
        Stats->SetMana(9.f);
        GAS_CHECK(ASC->TryActivateAbility(Handle) == Result::CannotAffordCost);
        GAS_CHECK(Stats->GetMana() == 9 && Enemy->GetHealth() == 100 && Skill->GetCooldownTimeRemaining() == 0);
        Stats->SetMana(30.f);

        GAS_CHECK(ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack) == Result::Success);
        GAS_CHECK(!Skill->IsActive() && !ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking));
        GAS_CHECK(Stats->GetMana() == 20 && Enemy->GetHealth() == 80);
        GAS_CHECK(ASC->TryActivateAbility(Handle) == Result::OnCooldown);
        GAS_CHECK(Stats->GetMana() == 20 && Enemy->GetHealth() == 80 && Skill->GetCooldownTimeRemaining() == 3);
        const auto Dt = Core::FTime::FromBase(1.f / static_cast<float>(Hz));
        for (int Frame = 0; Frame < 3 * Hz - 1; ++Frame) World->Tick(Dt);
        GAS_CHECK(ASC->TryActivateAbility(Handle) == Result::OnCooldown);
        World->Tick(Dt);
        GAS_CHECK(ASC->TryActivateAbility(Handle) == Result::Success);
        GAS_CHECK(Stats->GetMana() == 10 && Enemy->GetHealth() == 60);
        ASC->ClearAbility(Handle);
        GAS_CHECK(ASC->TryActivateAbility(Handle) == Result::NotGranted);
        World->EndPlay();
        std::printf("[GAS] T1/T2 PASS dt=1/%d Mana=20 HP=80 retry=3s TagsBlocked CannotAffordCost OnCooldown\n", Hz);
        return true;
    }

    static bool CheckDeath() {
        Asset::FAssetManager Assets{"Templates/ThirdPerson/Content"};
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        RegisterParticleAssetTypes(Assets);
        World->SetAssets(&Assets);
        auto* Actor = World->SpawnActor(ATestCharacter::StaticClass());
        GAS_CHECK(Actor && World->BeginPlay());
        auto* ASC = UAbilitySystemComponent::Find(Actor);
        GAS_CHECK(ASC && ASC->GetAttributeSet<UDemoAttributeSet>()->GetHealth() == 100);
        int DeathEvents{}, ParentEvents{};
        ASC->GetGameplayEventDelegate(TAG_Demo_Event_Death).Add([&](const FGameplayEventData& Event) {
            if (Event.Target == Actor && ASC->HasMatchingGameplayTag(TAG_Demo_State_Dead)) ++DeathEvents;
        });
        ASC->GetGameplayEventDelegate(FGameplayTag::Find("Demo.Event")).Add([&](const auto&) { ++ParentEvents; });
        GAS_CHECK(ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack) == EAbilityActivationResult::Success);
        GAS_CHECK(ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking));
        auto Spec = ASC->MakeOutgoingSpec(GE_Demo_Damage::StaticClass());
        Spec.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, 200);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
        GAS_CHECK(DeathEvents == 1 && ParentEvents == 0);
        GAS_CHECK(ASC->GetAttributeSet<UDemoAttributeSet>()->GetHealth() == 0);
        GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking));
        GAS_CHECK(ASC->FindAbilitySpecByTag(TAG_Demo_Ability_Death)->Instance->IsActive());
        GAS_CHECK(ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack) == EAbilityActivationResult::TagsBlocked);
        World->EndPlay();
        std::puts("[GAS] T10 PASS HP=0 Death=1 GA_Demo_Death active, attack cancelled/blocked");
        return true;
    }

    static bool CheckStaminaClock() {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* Actor = World->SpawnActor(AActor::StaticClass());
        GAS_CHECK(Actor && Actor->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));
        auto* ASC = UAbilitySystemComponent::Find(Actor);
        GAS_CHECK(ASC && World->BeginPlay());
        auto* Stats = ASC->InitAttributeSet<UHunterAttributeSet>();
        GAS_CHECK(Stats);
        const auto Apply = [&](const CoreUObject::UClass* Class) {
            ASC->ApplyGameplayEffectSpecToSelf(ASC->MakeOutgoingSpec(Class));
        };
        Apply(GE_HunterStaminaRegen::StaticClass());
        for (int i = 0; i < 3; ++i) {
            Apply(GE_HunterEvadeCost::StaticClass());
            Apply(GE_HunterStaminaRegenDelay::StaticClass());
            World->Tick(Core::FTime::FromBase(.5f));
            GAS_CHECK(Stats->GetStamina() == 100.f - (i + 1)*30.f);
        }
        World->Tick(Core::FTime::FromBase(1.5f));
        GAS_CHECK(Stats->GetStamina() == 30.f);
        World->Tick(Core::FTime::FromBase(4.f));
        GAS_CHECK(Stats->GetStamina() == 100.f);
        World->EndPlay();
        std::puts("[GAS] Stamina clock PASS refreshed delay 100->70->40->10->30->100");
        return true;
    }

    static bool CheckSwordWindows(UWorld* World, ATestCharacter* Pawn, UAbilitySystemComponent* ASC) {
        auto* Gauge=ASC->GetAttributeSet<UHunterAttributeSet>();
        const auto SavedLoadout=Gauge->Loadout;
        const float SavedLevel=Gauge->GetSpiritLevel(), SavedGauge=Gauge->GetSpirit();

        auto* Spec=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado"));
        GAS_CHECK(Spec && Pawn->Stance() && !Pawn->Stance()->HammerEquipped());
        GAS_CHECK(Spec->Instance->GetClass()==GA_YadoBasic::StaticClass());
        auto Basic=Spec->Handle;
        auto* Fade=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.FadeSlash"));
        auto* Thrust=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Thrust"));
        GAS_CHECK(Fade && Thrust);
        auto Handle=Basic;
        auto Start=Pawn->GetActorTransform();
        Core::FInput Input;
        Input.SetFocused(true);
        Input.SetGameInputEnabled(true);
        for (int Hz : {30,60}) {
            using P = Core::FInput::FPad;
            auto Frame = [&](unsigned Buttons, bool Connected=true) {
                Input.BeginFrame();
                ++Input.PadFrame;
                Input.Pad.Connected = Connected;
                Input.Pad.Buttons = Buttons;
                Pawn->Input(Input,1.f/Hz);
            };
            Frame(0);
            Frame(P::North);
            Frame(0,false);
            Frame(P::North|P::East);
            GAS_CHECK(!ASC->FindAbilitySpecFromHandle(Basic)->Instance->IsActive() && !ASC->IsAbilityActive(FGameplayTag::Find("Ability.Hunter.Yado.FadeSlash")));
            Frame(0);
            Frame(P::North);
            Frame(P::North|P::East);
            GAS_CHECK(ASC->IsAbilityActive(FGameplayTag::Find("Ability.Hunter.Yado.FadeSlash")) && !ASC->FindAbilitySpecFromHandle(Basic)->Instance->IsActive());
            Pawn->Stance()->Action(ECombatAction::None,ECombatEdge::Cancel,{});
            // A held single pad press commits on the next frame instead of waiting .055 s.
            Frame(0);
            Frame(P::North);
            GAS_CHECK(!ASC->FindAbilitySpecFromHandle(Basic)->Instance->IsActive());
            Frame(P::North);
            GAS_CHECK(ASC->FindAbilitySpecFromHandle(Basic)->Instance->IsActive());
            Pawn->Stance()->Action(ECombatAction::None,ECombatEdge::Cancel,{});
            // R1 (RB) sprints like Shift while held.
            auto* Movement=Pawn->GetCharacterMovement();
            Frame(0);
            const float Jog=Movement->GetMaxWalkSpeed();
            GAS_CHECK(Jog!=Pawn->GetSprintSpeed());
            Frame(P::RB);
            GAS_CHECK(Movement->GetMaxWalkSpeed()==Pawn->GetSprintSpeed());
            Frame(0);
            GAS_CHECK(Movement->GetMaxWalkSpeed()==Jog);
            // R3 lock-on (keyboard 0) works only in the boss arena.
            Frame(P::RS);
            Frame(0);
            GAS_CHECK(!Pawn->IsLockedOn());
            Input.BeginFrame();
            ++Input.PadFrame;
            Input.SetKey(Core::EKey::Zero,true);
            GAS_CHECK(Input.WasPressed(Core::EKey::Zero,Core::EInputRoute::Game));
            Pawn->Input(Input,1.f/Hz);
            Input.SetKey(Core::EKey::Zero,false);
            Frame(0);
            GAS_CHECK(!Pawn->IsLockedOn());
            if (auto* Hud=World->GetHUD()) {
                // The HUD lock ring follows the lock state every frame.
                GAS_CHECK(!Hud->HasLockOnMarker());
                Hud->SetLockOnMarker(true,Pawn->GetActorLocation());
                GAS_CHECK(Hud->HasLockOnMarker());
                Frame(0);
                GAS_CHECK(!Hud->HasLockOnMarker());
            }
            Frame(0,false);
        }
        std::puts("[GAS] Hunter pad reconnect, adjacent chord, next-frame single, R1 sprint, no R3/0 lock outside boss arena and lock ring PASS");
        {
            // 06-A: clip sound key -> Event.Hunter.Sound -> GA_HunterSound -> GameplayCue.Hunter.Sound, once per key.
            auto* Audio=World->GetSubsystem<UAudioSubsystem>();
            GAS_CHECK(Audio);
            Core::FString Error;
            auto* Clip=World->GetAssets()->LoadAnimSequence("LocalHunter/plw_LongSword_100_101.masset",Error);
            GAS_CHECK(Clip);
            const Asset::FAnimNotifyEvent* Swing=nullptr;
            int Keys=0;
            for (const auto& K : Clip->GetNotifies()) if (K.mNotifyClass=="UAnimNotify_HunterSound") { Swing=&K; ++Keys; }
            GAS_CHECK(Keys==1 && Swing->mName=="Hunter.Swing" && std::abs(Swing->mTime*60-48)<.001 &&
                      Swing->mSoundAssets.size()==1 && Swing->mSoundAssets.front()=="LocalHunter/701037100.masset");
            Core::TArray<Uint8> Wave;
            double Seconds=0;
            GAS_CHECK(World->GetAssets()->LoadSound(Swing->mSoundAssets.front(),Wave,Seconds,Error) && Seconds>0);
            // The authored masset key plays through XAudio2; HunterEffects::Init's WAV preload has already initialized COM.
            auto Key=*Swing;
            Key.mSoundVolume=0.f;
            const auto Before=Audio->GetActiveSoundCount();
            GAS_CHECK(HunterSound::Dispatch(*Pawn->GetMesh(),Key) && Audio->GetActiveSoundCount()==Before+1);
            Key.mNotifyClass.clear();
            GAS_CHECK(!HunterSound::Dispatch(*Pawn->GetMesh(),Key) && Audio->GetActiveSoundCount()==Before+1);
            Audio->StopAllSounds();
            std::puts("[GAS] Hunter sound notify PASS 101 key 48f masset loads, Notify -> Event -> GA -> Cue -> 1 voice, plain key ignored");
        }
        // Two overlapping hurt volumes and one distant target, without AI or obstruction.
        AActor* Targets[3];
        UCharacterBaseAttributeSet* Health[3];
        for (int i=0;i<3;++i) {
            auto* T=Targets[i]=World->SpawnActor(AActor::StaticClass());
            GAS_CHECK(T && T->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));
            auto* S=UAbilitySystemComponent::Find(T);
            GAS_CHECK(S && S->InitAttributeSet<UCharacterBaseAttributeSet>());
            Health[i]=S->GetAttributeSet<UCharacterBaseAttributeSet>();
            Health[i]->SetMaxHealth(100);
            S->AddLooseGameplayTag(TAG_Character_Monster);
            auto X=Start;
            X.mScale={20,20,20};
            X.mLocation.z-=15;
            if (i==2) X.mLocation.x+=100;
            auto Root=CoreUObject::NewObject<USceneComponent>();
            auto* R=Root.get();
            GAS_CHECK(T->AddComponent(std::move(Root)) && T->SetRootComponent(R));
            GAS_CHECK(T->SetActorTransform(X));
        }
        const int Begin[]={49,45,23,14,12}, End[]={69,65,44,32,31}, Damage[]={13,12,12,8,10};
        for (int i=0;i<5;++i) for (int Hz : {30,60,1,0,-1}) {
            Pawn->SetActorTransform(Start);
            for(auto* H:Health) H->SetHealth(100);
            FGameplayEventData Req;
            Handle=i==2?Fade->Handle:i==3?Thrust->Handle:Basic;
            Req.Variant=101+i;
            Req.Direction={1,0,0};
            GAS_CHECK(ASC->TryActivateAbility(Handle,&Req)==EAbilityActivationResult::Success);
            auto* Move=static_cast<GA_HunterMove*>(ASC->FindAbilitySpecFromHandle(Handle)->Instance.get());
            auto& W=Move->HitWindows();
            int Keys=0;
            for(auto& K:Pawn->Hunter.Sequence()->GetNotifies()) if(K.mName=="Hunter.HitWindow") {
                ++Keys;
                GAS_CHECK(std::abs(K.mTime*60-Begin[i])<.001 &&
                          std::abs((K.mTime+K.mDuration)*60-End[i])<.001);
            }
            GAS_CHECK(Keys==1);
            if (Hz<0) {
                Input.BeginFrame();
                World->Input(Input,1.f/60);
                Pawn->Stance()->Tick(1.f/60);
                Move->CancelAbility();
                GAS_CHECK(!W.Begins && !W.Ends && !W.Contacts);
                for(auto* H:Health) GAS_CHECK(H->GetHealth()==100);
                continue;
            }
            const float Expected=Move->Damage(*Pawn->Stance(),float(Damage[i]));
            for(int n=0;n<180 && !W.Ends;++n) {
                float Dt=Hz==1?1.2f:1.f/(Hz?Hz:60);
                Input.BeginFrame();
                World->Input(Input,Dt);
                Pawn->Stance()->Tick(Dt);
                if (W.Begins && !W.Ends) {
                    auto* Box=Pawn->Hunter.BladeBox();
                    GAS_CHECK(Box && Box->IsHiddenInGame() && Box->ShouldDrawOnlyIfSelected());
                    FVector Base,Tip;
                    Pawn->Hunter.Blade(Base,Tip);
                    GAS_CHECK((Box->GetTransform().mLocation-(Base+Tip)*.5f).Length()<.02f);
                }
                if(!Hz && W.Begins) {
                    const auto Tag=FGameplayTag::Find("Ability.Hunter.Evade");
                    auto* Evade=ASC->FindAbilitySpecByTag(Tag);
                    auto* Stats=ASC->GetAttributeSet<UHunterAttributeSet>();
                    GAS_CHECK(Evade && Stats && W.Contacts==2);
                    FGameplayEventData Roll;
                    Roll.Variant=10;
                    Roll.Direction=Req.Direction;
                    const auto Stamina=Stats->GetStamina();
                    Stats->SetStamina(29);
                    GAS_CHECK(ASC->TryActivateAbility(Evade->Handle,&Roll)!=EAbilityActivationResult::Success);
                    GAS_CHECK(Move->IsActive() && !W.Ends && Stats->GetStamina()==29);
                    Stats->SetStamina(30);
                    // Force Play() to reject only the in-memory clip, without editing any file.
                    Core::FString Error;
                    auto* Clip=World->GetAssets()->LoadAnimSequence(
                        FHunterPose::AssetFolder()+"plw_LongSword_100_010.masset",Error);
                    GAS_CHECK(Clip && !Clip->IsRootLockForced());
                    Clip->SetForceRootLock(true);
                    ASC->TryActivateAbility(Evade->Handle,&Roll);
                    Clip->SetForceRootLock(false);
                    GAS_CHECK(!ASC->IsAbilityActive(Tag) && Stats->GetStamina()==30);
                    const int Before=W.Ticks;
                    Input.BeginFrame();
                    World->Input(Input,Dt);
                    Pawn->Stance()->Tick(Dt);
                    GAS_CHECK(Move->IsActive() && !W.Ends && W.Ticks>Before && W.Contacts==2);
                    GAS_CHECK(ASC->TryActivateAbility(Evade->Handle,&Roll)==EAbilityActivationResult::Success);
                    GAS_CHECK(ASC->IsAbilityActive(Tag) && !Move->IsActive() && W.Ends==1 && Stats->GetStamina()==0);
                    const int Closed=W.Ticks;
                    Input.BeginFrame();
                    World->Input(Input,Dt);
                    Pawn->Stance()->Tick(Dt);
                    GAS_CHECK(W.Ticks==Closed && W.Contacts==2);
                    Evade->Instance->CancelAbility();
                    FGameplayTagContainer Delay;
                    Delay.AddTag(FGameplayTag::Find("State.Hunter.StaminaRegenBlocked"));
                    ASC->RemoveActiveEffectsWithGrantedTags(Delay);
                    Stats->SetStamina(Stamina);
                }
            }
            std::printf("[GAS] motion=%d Hz=%d begin=%d ticks=%d end=%d contacts=%d\n",101+i,Hz,W.Begins,W.Ticks,W.Ends,W.Contacts);
            {
                GAS_CHECK(Pawn->Hunter.BladeBox()->IsHiddenInGame());
                GAS_CHECK(!Hz || W.NotifyEnds==1);
            }
            GAS_CHECK(W.Begins==1 && W.Ticks>0 && W.Ends==1 && W.Contacts==2);
            for(int j=0;j<3;++j)
                GAS_CHECK(std::abs(Health[j]->GetHealth()-(j==2?100:100-Expected))<.001f);
            if(Move->IsActive()) Move->CancelAbility();
            GAS_CHECK(W.Ends==1);
        }
        // Move the actual component away from the blade: no legacy line fallback.
        Pawn->SetActorTransform(Start);
        for(auto* H:Health) H->SetHealth(100);
        FGameplayEventData Miss;
        Handle=Basic;
        Miss.Variant=101;
        Miss.Direction={1,0,0};
        GAS_CHECK(ASC->TryActivateAbility(Handle,&Miss)==EAbilityActivationResult::Success);
        auto* Move=static_cast<GA_HunterMove*>(ASC->FindAbilitySpecFromHandle(Handle)->Instance.get());
        auto* Box=Pawn->Hunter.BladeBox();
        auto Original=Box->GetTransform();
        auto Offset=Original;
        Offset.mLocation.z+=50;
        GAS_CHECK(Box->SetTransform(Offset));
        Input.BeginFrame();
        World->Input(Input,1.2f);
        Pawn->Stance()->Tick(1.2f);
        GAS_CHECK(Move->HitWindows().NotifyEnds==1 && !Move->HitWindows().Contacts);
        for(auto* H:Health) GAS_CHECK(H->GetHealth()==100);
        auto Restored=Box->GetTransform();
        FVector Base,Tip;
        Pawn->Hunter.Blade(Base,Tip);
        Restored.mLocation=(Base+Tip)*.5f;
        GAS_CHECK(Box->SetTransform(Restored));
        Move->CancelAbility();
        struct Case { int Motion; const char* Tag; int Edges[6]; float Base; };
        const Case Skills[]={
            {106,"Ability.Hunter.Yado.Spirit",{44,64},16},
            {107,"Ability.Hunter.Yado.Spirit",{22,47},18},
            {108,"Ability.Hunter.Yado.Spirit",{11,26,31,48,77,100},27},
            {109,"Ability.Hunter.Yado.Spirit",{22,49},26},
            {128,"Ability.Hunter.Yado.Wire",{6,30},6},
            {147,"Ability.Hunter.Yado.Foresight",{62,85},18},
            {154,"Ability.Hunter.Yado.Draw",{8,22,29,45},22},
            {155,"Ability.Hunter.Yado.Draw",{18,42},16},
        };
        auto Step=[&](float Dt) {
            Input.BeginFrame();
            World->Input(Input,Dt);
            Pawn->Stance()->Tick(Dt);
        };
        // Exercise the real mouse chords and buffer the next phase before its link.
        auto ClipFor=[&](int ID) {
            Core::FString Error;
            return World->GetAssets()->LoadAnimSequence(
                FHunterPose::AssetFolder()+"plw_LongSword_100_"+std::to_string(ID)+".masset",Error);
        };
        auto ComboInput=[&](int ID) {
            using K=Core::EKey;
            K Key=ID==151 || (ID>=106 && ID<=109)?K::MouseX1:K::MouseLeft;
            K Other=ID==151?K::Space:ID==103?K::MouseRight:K::None;
            for(bool Down:{true,false}) {
                Input.BeginFrame();
                Input.SetKey(Key,Down);
                if(Other!=K::None) Input.SetKey(Other,Down);
                World->Input(Input,1.f/60);
            }
        };
        const int Links[]={70,66,48,33,32,65,48,101,75};
        for(int Hz:{30,60}) for(auto Chain : {
            std::vector<int>{101,102,104,105,102,103,107,108,109},
            std::vector<int>{101,106,107,108,109,151,154,107}}) {
            Pawn->SetActorTransform(Start);
            Gauge->SetSpirit(100);
            Gauge->SetSpiritLevel(3); // test timing with capped stacks
            ComboInput(101);
            for(size_t i=1;i<Chain.size();++i) {
                int From=Chain[i-1], To=Chain[i];
                GAS_CHECK(Pawn->Hunter.Sequence()==ClipFor(From));
                for(auto* H:Health) H->SetHealth(100);
                ComboInput(To);
                int Frames=0;
                while(Pawn->Hunter.Sequence()==ClipFor(From) && Frames<240) {
                    Step(1.f/Hz);
                    Frames+=60/Hz;
                }
                std::printf("[GAS] combo %d -> %d Hz=%d frame=%d\n",From,To,Hz,Frames);
                GAS_CHECK(Pawn->Hunter.Sequence()==ClipFor(To));
                if(From!=151) {
                    int Link=From==154?46:Links[From-101];
                    GAS_CHECK(Frames>=Link && Frames<=Link+60/Hz);
                }
            }
            ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Spirit"))->Instance->CancelAbility();
            FGameplayTagContainer Regen;
            Regen.AddTag(FGameplayTag::Find("State.Yado.SpiritRegen"));
            ASC->RemoveActiveEffectsWithGrantedTags(Regen);
        }
        std::puts("[GAS] Sword combos PASS mouse chords, early buffer, link timing and draw at 30/60 Hz");
        // Start empty. Three basic contacts fund the chain; the opening 106 is free.
        // Multiple targets and the three windows of 108 must not multiply the reward.
        for(int Finish:{0,1,2}) {
            Pawn->SetActorTransform(Start);
            Gauge->SetSpirit(0);
            Gauge->SetSpiritLevel(0);
            const int Chain[]={101,102,104,106,107,108,109};
            const int After[]={25,50,75,75,60,45,30};
            const auto Guard=FGameplayTag::Find("State.Hunter.HitProtected");
            ComboInput(101);
            for(int i=0;i<7;++i) {
                const int ID=Chain[i];
                GAS_CHECK(Pawn->Hunter.Sequence()==ClipFor(ID));
                // Keep the fixtures in range independently of accumulated root motion.
                Pawn->SetActorTransform(Start);
                for(auto* H:Health) H->SetHealth(100);
                if(ID==109 && Finish==1) {
                    auto Far=Start;
                    Far.mLocation.y+=60;
                    Pawn->SetActorTransform(Far);
                }
                if(ID==109 && Finish==2)
                    for(int j=0;j<2;++j) UAbilitySystemComponent::Find(Targets[j])->AddLooseGameplayTag(Guard);
                for(int n=0;n<Links[ID-101];++n) Step(1.f/60);
                GAS_CHECK(Gauge->GetSpirit()==After[i]);
                GAS_CHECK(Gauge->GetSpiritLevel()==(ID==109 && Finish==0?1:0));
                if(i<6) ComboInput(Chain[i+1]);
            }
            if(Finish==2)
                for(int j=0;j<2;++j) UAbilitySystemComponent::Find(Targets[j])->RemoveLooseGameplayTag(Guard);
            ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Spirit"))->Instance->CancelAbility();
        }
        std::puts("[GAS] Spirit progression PASS empty to 75 to 15; only damaging roundslash upgrades");
        {
            auto Swap=[&] {
                for(bool Down:{true,false}) {
                    Input.BeginFrame();
                    Input.SetKey(Core::EKey::B,Down);
                    World->Input(Input,1.f/60);
                }
            };
            Swap();
            GAS_CHECK(Pawn->Stance()->HammerEquipped() && Pawn->Hunter.HammerBox());
            GAS_CHECK(Pawn->Hunter.Play(101,true));
            const float Cube=std::max({Pawn->HammerHalfExtent.x,Pawn->HammerHalfExtent.y,Pawn->HammerHalfExtent.z})*2.f;
            GAS_CHECK((Pawn->Hunter.HammerBox()->GetBoxExtent()-FVector{Cube,Cube,Cube}).Length()<.0001f);
            struct HammerCase { int Motion,End,Count,Damage; const char* Tag; };
            const HammerCase Cases[]={
                {1101,65,1,18,"Basic"},{1102,64,1,20,"Basic"},{1103,51,1,34,"Basic"},
                {1104,46,1,16,"Side"},{1105,41,1,18,"Side"},
                {1106,32,1,44,"ChargedSwing"},{1107,32,1,18,"ChargedSwing"},
                {1108,38,1,64,"Uppercut"},{1109,89,2,120,"ChargedSlam"},
                {1110,79,1,28,"Spin"},{1111,31,1,24,"Spin"},{1112,47,1,30,"Spin"},
                {1113,41,1,22,"Spin"},{1114,42,1,28,"Spin"},{1115,52,1,45,"Spin"},
                {1134,87,1,18,"Slam"},{1136,41,1,22,"Slam"},{1138,42,1,28,"Slam"},
                {1140,123,3,74,"Slam"},{1101,65,1,0,"Basic"}
            };
            GAS_CHECK(Pawn->Hunter.HammerBox()->IsHiddenInGame() && Pawn->Hunter.KickBox()->IsHiddenInGame());
            const auto Offset=Pawn->HammerOffset;
            const auto Armor=FGameplayTag::Find("State.Hunter.Graji.SuperArmor");
            GAS_CHECK(Armor.IsValid());
            auto ArmoredHit=[&]() {
                FGameplayTagContainer Protection;
                Protection.AddTag(FGameplayTag::Find("State.Hunter.HitProtected"));
                ASC->RemoveActiveEffectsWithGrantedTags(Protection);
                auto* Enemy=UAbilitySystemComponent::Find(Targets[0]);
                const float HP=Gauge->GetHealth();
                auto Damage=Enemy->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                Damage.SetSetByCallerMagnitude(TAG_Data_Damage,10);
                Enemy->ApplyGameplayEffectSpecToTarget(Damage,ASC);
                const bool Kept=Gauge->GetHealth()==HP-10 && ASC->HasMatchingGameplayTag(Armor)
                    && !ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned);
                Gauge->SetHealth(HP);
                ASC->RemoveActiveEffectsWithGrantedTags(Protection);
                return Kept;
            };
            // Hammer swing keys reach the Sound GA once each up to the case's last window frame.
            auto& SoundEvents=ASC->GetGameplayEventDelegate(FGameplayTag::Find("Event.Hunter.Sound"));
            int HammerSwings=0, SwingTotal=0;
            // Hammer clips carry only swing sound keys, so every sound event here is one of them, whichever asset was picked.
            auto SwingWatch=SoundEvents.Add([&](const FGameplayEventData& Event) {
                HammerSwings+=Event.SoundAsset.ends_with(".masset") && Event.SoundAsset.starts_with("LocalHunter/");
            });
            // Doubled W charge damage (1109: 120) exceeds the default 100 HP.
            for(auto* H:Health) H->SetMaxHealth(200);
            for(auto Test:Cases) {
                int ExpectedSwings=0;
                Core::FString ClipError;
                const auto* HammerClip=World->GetAssets()->LoadAnimSequence("LocalHunter/plw_Hammer_100_"+std::to_string(Test.Motion-1000)+".masset",ClipError);
                GAS_CHECK(HammerClip);
                for(const auto& K:HammerClip->GetNotifies())
                    ExpectedSwings+=K.mName=="Hunter.HammerSwing" && K.mNotifyClass=="UAnimNotify_HunterSound" && K.mTime*60<=Test.End;
                const int SwingsBefore=HammerSwings;
                Pawn->SetActorTransform(Start);
                for(auto* H:Health) H->SetHealth(200);
                if(!Test.Damage) Pawn->HammerOffset.z+=200;
                auto* Spec=ASC->FindAbilitySpecByTag(FGameplayTag::Find((std::string("Ability.Hunter.Graji.")+Test.Tag).c_str()));
                FGameplayEventData Request;
                Request.Variant=Test.Motion;
                GAS_CHECK(!ASC->HasMatchingGameplayTag(Armor));
                GAS_CHECK(Spec && ASC->TryActivateAbility(Spec->Handle,&Request)==EAbilityActivationResult::Success);
                Step((Test.End+.1f)/(60.f*1.35f));
                GAS_CHECK(ASC->HasMatchingGameplayTag(Armor)==(Test.Motion>=1106 && Test.Motion<=1115));
                auto& W=static_cast<GA_HunterMove*>(Spec->Instance.get())->HitWindows();
                std::printf("[GAS] hammer %d windows=%d/%d contacts=%d HP=%.1f\n",Test.Motion,W.Begins,W.Ends,W.Contacts,Health[0]->GetHealth());
                GAS_CHECK(W.Begins==Test.Count && W.NotifyEnds==Test.Count && W.Ticks>0);
                GAS_CHECK(W.Contacts==(Test.Damage?2*Test.Count:0));
                GAS_CHECK(Health[0]->GetHealth()==200-Test.Damage && Health[1]->GetHealth()==200-Test.Damage && Health[2]->GetHealth()==200);
                GAS_CHECK(HammerSwings-SwingsBefore==ExpectedSwings);
                // Every hammer attack uses the same cube: longest head half extent x2.
                if(Test.Damage) GAS_CHECK((Pawn->Hunter.HammerBox()->GetBoxExtent()-FVector{Cube,Cube,Cube}).Length()<.0001f);
                SwingTotal+=ExpectedSwings;
                Spec->Instance->CancelAbility();
            }
            for(auto* H:Health) { H->SetMaxHealth(100); H->SetHealth(100); }
            SoundEvents.Remove(SwingWatch);
            // Keys reached before each case's last window: 1101x2, 1102, 1103, 1106-1109, 1110x2, 1111, 1112, 1114, 1115x2.
            GAS_CHECK(SwingTotal==15);
            std::printf("[GAS] Hammer swing sound PASS %d keys -> Event.Hunter.Sound -> GA_HunterSound\n",SwingTotal);
            Pawn->HammerOffset=Offset;
            for(int Stage=1;Stage<=3;++Stage) {
                Input.BeginFrame(); Input.SetKey(Core::EKey::W,true);
                World->Input(Input,1.f/60);
                GAS_CHECK(ASC->IsAbilityActive(FGameplayTag::Find("Ability.Hunter.Graji.Charge")));
                Step(.1f+.8f*(Stage-1));
                GAS_CHECK(ArmoredHit());
                Input.BeginFrame(); Input.SetKey(Core::EKey::W,false);
                World->Input(Input,1.f/60);
                const char* Name=Stage==1?"ChargedSwing":Stage==2?"Uppercut":"ChargedSlam";
                auto* Released=ASC->FindAbilitySpecByTag(FGameplayTag::Find((std::string("Ability.Hunter.Graji.")+Name).c_str()));
                GAS_CHECK(Released && Released->Instance->IsActive());
                GAS_CHECK(ArmoredHit() && Released->Instance->IsActive());
                GAS_CHECK(!ASC->IsAbilityActive(FGameplayTag::Find("Ability.Hunter.Graji.Charge")));
                Released->Instance->CancelAbility();
                GAS_CHECK(!ASC->HasMatchingGameplayTag(Armor));
            }
            Input.BeginFrame(); Input.SetKey(Core::EKey::E,true);
            World->Input(Input,1.f/60);
            GAS_CHECK(ArmoredHit());
            Input.BeginFrame(); Input.SetKey(Core::EKey::E,false);
            World->Input(Input,1.f/60);
            Step(.45f);
            GAS_CHECK(ArmoredHit());
            for(int n=0;n<240 && ASC->HasMatchingGameplayTag(Armor);++n) Step(1.f/60);
            GAS_CHECK(!ASC->HasMatchingGameplayTag(Armor));
            std::puts("[GAS] Hammer armor PASS W charge and releases, E spin and finish, damage, cancel and expiry");
            auto* Fx=Pawn->Stance()->Effects();
            GAS_CHECK(Fx);
            const float OriginalScale=Pawn->HammerImpactScale;
            auto BurstCount=[&](float Scale) {
                Fx->AgeBy(10.f); Fx->Break(true);
                Pawn->HammerImpactScale=Scale;
                Fx->Style(1101,0,false);
                Fx->Burst(1,Start.mLocation,{0,0,1},{1,0,0});
                return Fx->Count();
            };
            const auto Small=BurstCount(.5f);
            GAS_CHECK(Small>0 && BurstCount(1.5f)>Small);
            Pawn->HammerImpactScale=OriginalScale;
            std::puts("[GAS] Hammer PASS three charge releases and impact scale");
            {
                // Pad: △ basic, R2 hold/release charge, ○ spin. Each call is one polled pad frame.
                using P=Core::FInput::FPad;
                auto Pad=[&](unsigned Buttons, FVector2 Move={}) {
                    Input.BeginFrame();
                    ++Input.PadFrame;
                    Input.Pad.Connected=true;
                    Input.Pad.Buttons=Buttons;
                    Input.Pad.Move=Move;
                    Pawn->Input(Input,1.f/60);
                    Pawn->Stance()->Tick(1.f/60);
                };
                auto Idle=[&] {
                    Pawn->Stance()->Action(ECombatAction::None,ECombatEdge::Cancel,{});
                    for(int n=0;n<240 && Pawn->Stance()->View().Motion;++n) Pad(0);
                    Pad(0);
                };
                Idle();
                GAS_CHECK(!Pawn->Stance()->View().Motion);
                Pad(P::North);
                GAS_CHECK(Pawn->Stance()->View().Motion==101);
                Idle();
                Pad(P::RT);
                for(int n=0;n<6;++n) Pad(P::RT);
                GAS_CHECK(Pawn->Stance()->View().Motion==116);
                Pad(0);
                GAS_CHECK(Pawn->Stance()->View().Motion==106);
                Idle();
                Pad(P::East);
                GAS_CHECK(Pawn->Stance()->View().Motion==111 && Pawn->Stance()->View().Whirlwind);
                Idle();
                Pawn->ConsumeMovementInputVector();
                Pad(0,{0.f,1.f});
                const auto Walk=Pawn->ConsumeMovementInputVector();
                Pad(0);
                GAS_CHECK(!Pawn->Stance()->View().Motion && Walk.LengthSquared()>.5f);
                std::puts("[GAS] Hammer pad PASS triangle basic, R2 charge release, circle spin, stick walk");
            }
            Swap();
            GAS_CHECK(!Pawn->Stance()->HammerEquipped());
            std::puts("[GAS] Hammer PASS 19 motions, notify counts, target damage, adjustable box miss");
        }
        auto Kick=[&]() {
            Input.BeginFrame();
            Input.SetKey(Core::EKey::Y,true);
            World->Input(Input,1.f/60);
            Input.BeginFrame();
            Input.SetKey(Core::EKey::Y,false);
            World->Input(Input,1.f/60);
        };
        for(int Mode:{0,1,2,3}) {
            auto X=Start;
            if(Mode==1) X.mLocation.y+=60;
            Pawn->SetActorTransform(X);
            // Gauge overflow no longer promotes, so the kick fixtures set the level directly.
            Gauge->SetSpiritLevel(Mode==2?0:2);
            Gauge->SetSpirit(Mode==2?0:25);
            Gauge->Loadout.ColorTime=60;
            auto Guard=FGameplayTag::Find("State.Hunter.HitProtected");
            for(int j=0;j<2;++j) {
                Health[j]->SetHealth(100);
                if(Mode==3) UAbilitySystemComponent::Find(Targets[j])->AddLooseGameplayTag(Guard);
            }
            const auto Armor=FGameplayTag::Find("State.Hunter.Yado.Wire.SuperArmor");
            GAS_CHECK(Armor.IsValid() && !ASC->HasMatchingGameplayTag(Armor));
            {
                // HUD: Y is usable only with a color level and the 75 s color timer reaches Lua.
                Step(1.f/60);
                const auto View=Pawn->Stance()->View();
                GAS_CHECK(View.CanWire==(Mode!=2) && View.ColorDuration==75.f);
                GAS_CHECK(View.ColorSeconds>59.9f && View.ColorSeconds<=60.f);
                GAS_CHECK(RunLuaHunterHUDCheck(*World,*Pawn,View.CanWire,View.ColorSeconds));
                if(Mode==2) {
                    Gauge->SetSpirit(100);
                    GAS_CHECK(!Pawn->Stance()->View().CanWire);
                    Gauge->SetSpirit(0);
                    std::puts("[GAS] Hunter HUD state PASS CanWire level/full-gauge/empty, 75 s ColorSeconds, Lua HunterHUDState");
                }
            }
            if(Mode==0) { Health[0]->SetMaxHealth(500); Health[0]->SetHealth(500); }
            if(Mode==2) {
                auto* Spec=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Wire"));
                FGameplayEventData Request;
                Request.Variant=128;
                for(float Partial:{0.f,99.f,100.f}) {
                    Gauge->SetSpirit(Partial);
                    auto* Previous=Pawn->Hunter.Sequence();
                    GAS_CHECK(ASC->TryActivateAbility(Spec->Handle,&Request)==EAbilityActivationResult::CannotAffordCost);
                    Kick();
                    GAS_CHECK(!Spec->Instance->IsActive() && Pawn->Hunter.Sequence()==Previous);
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(Armor) && Health[0]->GetHealth()==100);
                    GAS_CHECK(Gauge->GetSpirit()==Partial && Gauge->GetSpiritLevel()==0);
                }
                std::puts("[GAS] Wire PASS insufficient level rejected before animation");
                continue;
            }
            Kick();
            GAS_CHECK(Gauge->GetSpiritLevel()==2);
            GAS_CHECK(Gauge->GetSpirit()==25);
            GAS_CHECK(ASC->HasMatchingGameplayTag(Armor));
            auto* Wire=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Wire"));
            GAS_CHECK(Wire && Wire->Instance->IsActive());
            GAS_CHECK(!Pawn->Stance()->View().CanWire); // the kick owns its follow-up; Y is not shown as ready
            auto* Clip=Pawn->Hunter.Sequence();
            for(int n=0;n<180 && Pawn->Hunter.Sequence()==Clip;++n) Step(1.f/60);
            Core::FString Err;
            GAS_CHECK(Pawn->Hunter.Sequence()==World->GetAssets()->LoadAnimSequence(
                FHunterPose::AssetFolder()+"plw_LongSword_100_138.masset",Err));
            GAS_CHECK(Gauge->GetSpiritLevel()==(Mode==0?1:2));
            GAS_CHECK(Wire->Instance->IsActive());
            GAS_CHECK(!ASC->HasMatchingGameplayTag(FGameplayTag::Find("Ability.Hunter.Yado.HelmBreaker")));
            const float Height=Pawn->GetActorLocation().z-X.mLocation.z;
            std::printf("[GAS] kick mode=%d height=%.3f\n",Mode,Height);
            GAS_CHECK(std::abs(Height-(Mode==0?5.f:0.f))<.02f);
            if(Mode==0) {
                GAS_CHECK(ASC->HasMatchingGameplayTag(Armor));
                const float HP=Gauge->GetHealth();
                auto* Enemy=UAbilitySystemComponent::Find(Targets[0]);
                auto Incoming=Enemy->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                Incoming.SetSetByCallerMagnitude(TAG_Data_Damage,10);
                Enemy->ApplyGameplayEffectSpecToTarget(Incoming,ASC);
                GAS_CHECK(Gauge->GetHealth()==HP-10 && Wire->Instance->IsActive());
                GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned));
                Gauge->SetHealth(HP);
                FGameplayTagContainer Protection;
                Protection.AddTag(Guard);
                ASC->RemoveActiveEffectsWithGrantedTags(Protection);
                const auto Near=Targets[1]->GetActorTransform();
                auto Far=Near;
                Far.mLocation.x+=100;
                Targets[1]->SetActorTransform(Far);
                const auto Original=Targets[0]->GetActorTransform();
                auto Side=Original;
                Side.mScale={1,1,1};
                const auto Facing=Pawn->GetActorTransform().mRotation.ForwardVector();
                Side.mLocation=Pawn->GetActorLocation();
                Side.mLocation.x-=Facing.y;
                Side.mLocation.y+=Facing.x;
                Side.mLocation.z=Start.mLocation.z-.9f;
                Targets[0]->SetActorTransform(Side);
                GAS_CHECK(Pawn->GetCharacterMovement()->GetMovementMode()==EMovementMode::None);
                Step(.42f);
                Side.mLocation.x+=30;
                Targets[0]->SetActorTransform(Side); // guaranteed even outside blade reach
                const float Before=Health[0]->GetHealth(), MissHP=Health[1]->GetHealth();
                const auto& Hits=static_cast<GA_YadoWire*>(Wire->Instance.get())->HitWindows();
                GAS_CHECK(!Hits.Contacts);
                Step(.031f);
                GAS_CHECK(Hits.Contacts==1 && Health[0]->GetHealth()==Before);
                Targets[0]->SetActorTransform(Far);
                Step(.39f);
                GAS_CHECK(Health[0]->GetHealth()==Before);
                Step(.01f);
                for(int n=1;n<=6;++n) {
                    if(n>1) Step(.10f);
                    GAS_CHECK(std::abs(Health[0]->GetHealth()-(Before-n*66.f))<.01f);
                    if(n==4) Targets[1]->SetActorTransform(Near);
                }
                Targets[0]->SetActorTransform(Original);
                GAS_CHECK(Hits.Begins==0 && Hits.Contacts==1 && Health[1]->GetHealth()==MissHP);
                std::puts("[GAS] Helm PASS delayed six hits, moving victim, late miss and no duplicate");
                GAS_CHECK(Pawn->Hunter.Sequence()==World->GetAssets()->LoadAnimSequence(
                    FHunterPose::AssetFolder()+"plw_LongSword_100_138.masset",Err));
                GAS_CHECK(Gauge->GetSpiritLevel()==1 && Gauge->GetSpirit()==25);
            }
            // This fixture ticks the stance without gravity. 138 releases 10 cm above ground.
            GAS_CHECK(std::abs(Pawn->GetActorLocation().z-X.mLocation.z-(Mode==0?.10f:0.f))<.02f);
            GAS_CHECK(Pawn->GetCharacterMovement()->GetMovementMode()!=EMovementMode::Flying);
            if(Mode==0) {
                GAS_CHECK(ASC->HasMatchingGameplayTag(Armor));
                for(int n=0;n<360 && Wire->Instance->IsActive();++n) Step(1.f/60);
                GAS_CHECK(!Wire->Instance->IsActive());
                Health[0]->SetMaxHealth(100);
                std::puts("[GAS] Wire armor PASS damage without stun, six hits and natural expiry");
            }
            Wire->Instance->CancelAbility();
            GAS_CHECK(!ASC->HasMatchingGameplayTag(Armor));
            if(Mode==3) for(int j=0;j<2;++j) UAbilitySystemComponent::Find(Targets[j])->RemoveLooseGameplayTag(Guard);
            GAS_CHECK(!ASC->HasMatchingGameplayTag(FGameplayTag::Find("Cooldown.Hunter.Yado.Wire")));
        }
        {
            auto* Actor=World->SpawnActor(ACharacter::StaticClass());
            auto* Body=static_cast<ACharacter*>(Actor);
            GAS_CHECK(Body && Body->GetCapsuleComponent());
            for(bool Aim:{false,true}) {
                auto Far=Start;
                Far.mLocation.x+=100;
                Body->SetActorTransform(Far);
                Pawn->SetActorTransform(Start);
                auto& Pose=Pawn->Hunter;
                GAS_CHECK(Pose.Play(128));
                Pose.RememberKickTarget(Body);
                Pose.BeginKickLift();
                Pose.Sample(Pose.Length(),true);
                GAS_CHECK(Pose.Play(138));
                auto Below=Pawn->GetActorTransform();
                Below.mLocation.z=Start.mLocation.z;
                Body->SetActorTransform(Below);
                if(Aim) Pose.AimPlunge();
                Pose.Sample(.45f,true);
                auto Gap=Pawn->GetActorLocation()-Body->GetActorLocation();
                GAS_CHECK(std::abs(Gap.z-.10f)<.02f);
                Gap.z=0;
                GAS_CHECK(Gap.Length()>=Body->GetCapsuleComponent()->GetScaledCapsuleRadius().GetBase()
                    +Pawn->GetCapsuleComponent()->GetScaledCapsuleRadius().GetBase());
                GAS_CHECK(Pawn->GetCharacterMovement()->GetMovementMode()==EMovementMode::Falling);
            }
            World->DestroyActor(CoreUObject::MakeObjectRef(Actor));
            std::puts("[GAS] Wire landing PASS both drops clear victim capsule");
        }
        Pawn->SetActorTransform(Start);
        Gauge->SetSpiritLevel(1);
        for(auto* H:Health) H->SetHealth(100);
        Kick();
        Step(.3f);
        auto* PendingKick=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Wire"));
        GAS_CHECK(PendingKick->Instance->IsActive() && Health[0]->GetHealth()<100);
        PendingKick->Instance->CancelAbility();
        GAS_CHECK(Gauge->GetSpiritLevel()==1);
        FGameplayTagContainer WireCleanup;
        WireCleanup.AddTag(FGameplayTag::Find("Cooldown.Hunter.Yado.Wire"));
        ASC->RemoveActiveEffectsWithGrantedTags(WireCleanup);
        std::puts("[GAS] Auto kick PASS hit, miss, no color, protected, cancel before plunge");
        Pawn->SetActorTransform(Start);
        Kick();
        Step(.6f);
        GAS_CHECK(Gauge->GetSpiritLevel()==0);
        Step(.2f);
        const float BeforeCancel=Health[0]->GetHealth();
        PendingKick->Instance->CancelAbility();
        GAS_CHECK(Pawn->GetCharacterMovement()->GetMovementMode()==EMovementMode::Falling);
        Step(1.f);
        GAS_CHECK(Health[0]->GetHealth()==BeforeCancel);
        Gauge->SetSpiritLevel(1);
        std::puts("[GAS] Wire PASS cancel during descent, no orphan hits");
        FGameplayEventData DirectDrop;
        DirectDrop.Variant=136;
        GAS_CHECK(ASC->TryActivateAbility(PendingKick->Handle,&DirectDrop)!=EAbilityActivationResult::Success);
        GAS_CHECK(!PendingKick->Instance->IsActive() && Gauge->GetSpiritLevel()==1);
        for(const auto& Skill:Skills) for(int Hz:{30,60,1,0}) {
            Pawn->SetActorTransform(Start);
            Gauge->SetSpirit(100);
            Gauge->SetSpiritLevel(2);
            Gauge->Loadout.ColorTime=60;
            for(auto* H:Health) H->SetHealth(100);
            auto* S=ASC->FindAbilitySpecByTag(FGameplayTag::Find(Skill.Tag));
            GAS_CHECK(S && S->Instance->IsA<GA_YadoBase>());
            auto* Attack=static_cast<GA_YadoBase*>(S->Instance.get());
            if(Skill.Motion==154) Gauge->SetSpirit(Hz?10.f:75.f);
            Miss.Variant=Skill.Motion;
            GAS_CHECK(ASC->TryActivateAbility(S->Handle,&Miss)==EAbilityActivationResult::Success);
            // Started from idle, 106 and 107 open the spirit chain for free.
            if(Skill.Motion<=109) GAS_CHECK(Gauge->GetSpirit()==(Skill.Motion<=107?100:85));
            if(Skill.Motion==147) GAS_CHECK(Gauge->GetSpirit()==100);
            int Count=0;
            for(const auto& K:Pawn->Hunter.Sequence()->GetNotifies()) if(K.mName=="Hunter.HitWindow") {
                GAS_CHECK(Count<3 && K.mSourceAbilityTag==Skill.Tag &&
                          std::abs(K.mTime*60-Skill.Edges[2*Count])<.001 &&
                          std::abs((K.mTime+K.mDuration)*60-Skill.Edges[2*Count+1])<.001);
                ++Count;
            }
            GAS_CHECK(Count>0 && (Count==3 || !Skill.Edges[2*Count]));
            const float Expected=Attack->Damage(*Pawn->Stance(),Skill.Base);
            auto& W=Attack->HitWindows();
            for(int n=0;n<180 && W.Ends<Count;++n) {
                Step(Hz==1?(Skill.Edges[2*Count-1]+.1f)/60.f:1.f/(Hz?Hz:60));
                if(!Hz && W.Begins) { Attack->CancelAbility(); break; }
            }
            std::printf("[GAS] skill=%d Hz=%d windows=%d/%d contacts=%d HP=%.2f\n",
                        Skill.Motion,Hz,W.Begins,W.Ends,W.Contacts,Health[0]->GetHealth());
            GAS_CHECK(W.Begins==(Hz?Count:1) && W.Ends==W.Begins && W.Contacts==2*W.Begins);
            GAS_CHECK(!Hz || W.NotifyEnds==Count);
            if(Skill.Motion==154) {
                // A full gauge no longer promotes the color level.
                GAS_CHECK(Gauge->GetSpirit()==(Hz?60:100) && Gauge->GetSpiritLevel()==2);
                GAS_CHECK(!ASC->HasMatchingGameplayTag(FGameplayTag::Find("State.Yado.SpiritRegen")));
            }
            GAS_CHECK(Health[2]->GetHealth()==100);
            const float InitialHP=100.f;
            if(Hz) for(int j=0;j<2;++j) GAS_CHECK(std::abs(Health[j]->GetHealth()-(InitialHP-Expected))<.01f);
            if(Attack->IsActive()) Attack->CancelAbility();
            FGameplayTagContainer Cleanup;
            Cleanup.AddTag(FGameplayTag::Find("Cooldown.Hunter.Yado.Wire"));
            Cleanup.AddTag(FGameplayTag::Find("State.Yado.SpiritRegen"));
            ASC->RemoveActiveEffectsWithGrantedTags(Cleanup);
        }
        Gauge->SetSpirit(10);
        Gauge->SetSpiritLevel(0);
        for(int i=0;i<4;++i) {
            Pawn->SetActorTransform(Start);
            for(auto* H:Health) H->SetHealth(100);
            Miss.Variant=101;
            GAS_CHECK(ASC->TryActivateAbility(Basic,&Miss)==EAbilityActivationResult::Success);
            Step(1.2f);
            GAS_CHECK(Gauge->GetSpirit()==std::min(100,10+25*(i+1)));
            GAS_CHECK(Gauge->GetSpiritLevel()==0);
            ASC->FindAbilitySpecFromHandle(Basic)->Instance->CancelAbility();
        }
        // Exercise the same melee entry point as an enemy attack Notify.
        struct MeleeAccess : GA_WeaponAttack {
            static auto Hit() { return &MeleeAccess::TryHitPlayer; }
        };
        auto Weapon=CoreUObject::NewObject<UBoxComponent>();
        auto* EnemyBox=Weapon.get();
        EnemyBox->SetName("WeaponOverlapBox");
        EnemyBox->SetBoxExtent({.1f,.1f,.1f});
        EnemyBox->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
        GAS_CHECK(Targets[0]->AddComponent(std::move(Weapon)));
        auto* EnemyASC=UAbilitySystemComponent::Find(Targets[0]);
        auto EnemyHandle=EnemyASC->GiveAbility(GA_MeleeAttack::StaticClass());
        GAS_CHECK(EnemyHandle.IsValid());
        auto* Melee=static_cast<GA_MeleeAttack*>(EnemyASC->FindAbilitySpecFromHandle(EnemyHandle)->Instance.get());
        auto HitOrigin=[&]() {
            EnemyBox->SetTransform(Start);
            return (Melee->*MeleeAccess::Hit())("",1.f,nullptr,0);
        };
        auto* Foresight=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Foresight"));
        auto Success=ASC->MakeOutgoingSpec(GE_YadoForesightSuccess::StaticClass());
        GAS_CHECK(Success.Def && Success.Def->GameplayCues.size()==1 &&
                  Success.Def->GameplayCues.front()==FGameplayTag::Find("GameplayCue.Hunter.ForesightSuccess"));
        GAS_CHECK(std::filesystem::exists(World->GetAssets()->GetContentRoot()/FHunterPose::AssetFolder()/"YadoParry65G60.wav"));
        for (int Case:{0,1,2,3,4}) {
            Pawn->SetActorTransform(Start);
            const float Initial=Case==3?0.f:20.f;
            Gauge->SetSpirit(Initial);
            Gauge->SetSpiritLevel(0);
            for(auto* H:Health) H->SetHealth(100);
            Miss.Variant=147;
            GAS_CHECK(ASC->TryActivateAbility(Foresight->Handle,&Miss)==EAbilityActivationResult::Success);
            GAS_CHECK(Gauge->GetSpirit()==Initial && Pawn->Stance()->View().ParryOpen);
            if(Case==2) {
                Step(35.f/60);
                GAS_CHECK(Gauge->GetSpirit()==Initial);
                EnemyBox->SetTransform(Start);
                GAS_CHECK(!Pawn->Stance()->TryMeleeParry(*Targets[0],""));
                GAS_CHECK(!Pawn->Stance()->View().ParryOpen && !Pawn->Stance()->View().CounterEmpowered);
            } else {
                Step(10.f/60);
                float HP=Gauge->GetHealth();
                const auto Backstep=Pawn->GetActorTransform();
                auto Away=Start;
                Away.mLocation.y+=3;
                Away.mLocation.x+=3;
                Pawn->SetActorTransform(Away);
                auto Outside=Start;
                Outside.mLocation.x+=3; // inside the world AABB, outside the diagonal corridor
                EnemyBox->SetTransform(Outside);
                GAS_CHECK(!Pawn->Stance()->TryDefend());
                GAS_CHECK(!Pawn->Stance()->TryMeleeParry(*Targets[0],""));
                auto Inside=Case==4?Start:Away;
                if (Case==0) Inside.mLocation=(Start.mLocation+Away.mLocation)*.5f;
                Outside=Inside;
                Outside.mLocation.z+=5;
                EnemyBox->SetTransform(Outside);
                GAS_CHECK(!Pawn->Stance()->TryMeleeParry(*Targets[0],""));
                EnemyBox->SetTransform(Inside);
                const auto Name=Targets[0]->GetName();
                Targets[0]->SetName("Malenia");
                auto Buildup=EnemyASC->MakeOutgoingSpec(GE_CharacterBase_Bleed::StaticClass());
                Buildup.StackCount=Case==0?89:90;
                const auto Bleed=EnemyASC->ApplyGameplayEffectSpecToTarget(Buildup,ASC);
                GAS_CHECK(ASC->GetActiveEffectStackCount(Bleed)==Buildup.StackCount);
                GAS_CHECK((Melee->*MeleeAccess::Hit())("",1.f,nullptr,0));
                GAS_CHECK(ASC->GetActiveEffectStackCount(Bleed)==(Case==0?89:0));
                ASC->RemoveActiveGameplayEffect(Bleed);
                Targets[0]->SetName(Name);
                GAS_CHECK(!Pawn->Stance()->TryMeleeParry(*Targets[0],""));
                Pawn->SetActorTransform(Backstep);
                GAS_CHECK(Gauge->GetHealth()==HP && Gauge->GetSpirit()==Initial && Gauge->GetSpiritLevel()==1);
                GAS_CHECK(!Pawn->Stance()->View().ParryOpen && Pawn->Stance()->View().CounterEmpowered);
                auto Guard=FGameplayTag::Find("State.Hunter.HitProtected");
                GAS_CHECK(ASC->HasMatchingGameplayTag(Guard)); // the 147 counter is protected until its motion ends
                if(Case==1) for(int j=0;j<2;++j) UAbilitySystemComponent::Find(Targets[j])->AddLooseGameplayTag(Guard);
                Step(75.f/60);
                GAS_CHECK(Gauge->GetSpirit()==Initial && Gauge->GetSpiritLevel()==1);
                Pawn->Stance()->Action(ECombatAction::Weapon,ECombatEdge::Press,{1,0,0});
                Step(1.f/60);
                GAS_CHECK(Pawn->Hunter.Sequence()==ClipFor(Case!=1?109:147));
                if(Case!=1) {
                    Pawn->SetActorTransform(Start);
                    const auto BeforeSlash=Health[0]->GetHealth();
                    Step(.85f);
                    GAS_CHECK(Health[0]->GetHealth()<BeforeSlash);
                    GAS_CHECK(Gauge->GetSpirit()==Initial && Gauge->GetSpiritLevel()==1);
                    ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Spirit"))->Instance->CancelAbility();
                } else for(int j=0;j<2;++j) UAbilitySystemComponent::Find(Targets[j])->RemoveLooseGameplayTag(Guard);
            }
            if(Foresight->Instance->IsActive()) Foresight->Instance->CancelAbility();
        }
        std::puts("[GAS] Foresight PASS guard consumed, protected contact, roundslash link, expiry and empty gauge");
        Pawn->SetActorTransform(Start);
        Gauge->SetSpirit(20);
        Gauge->SetSpiritLevel(0);
        for(auto* H:Health) H->SetHealth(100);
        Miss.Variant=147;
        GAS_CHECK(ASC->TryActivateAbility(Foresight->Handle,&Miss)==EAbilityActivationResult::Success);
        GAS_CHECK(HitOrigin());
        Step(1.45f);
        GAS_CHECK(Gauge->GetSpirit()==20 && std::abs(Health[0]->GetHealth()-80.2f)<.01f);
        Foresight->Instance->CancelAbility();
        // Two confirmed victims share one reward. No damage at blade contact.
        auto* DrawSpec=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Draw"));
        for(int Mode : {0,1,2}) {
            const bool Protected=Mode==1;
            Pawn->SetActorTransform(Start);
            Gauge->SetSpirit(20);
            Gauge->SetSpiritLevel(0);
            const auto Guard=FGameplayTag::Find("State.Hunter.HitProtected");
            for(int j=0;j<3;++j) {
                Health[j]->SetMaxHealth(500);
                Health[j]->SetHealth(500);
                if(Protected) UAbilitySystemComponent::Find(Targets[j])->AddLooseGameplayTag(Guard);
            }
            Miss.Variant=155;
            GAS_CHECK(ASC->TryActivateAbility(DrawSpec->Handle,&Miss)==EAbilityActivationResult::Success);
            auto Incoming=ASC->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
            Incoming.SetSetByCallerMagnitude(TAG_Data_Damage,10);
            const float Before=Gauge->GetHealth();
            if (Mode==2) {
                auto Far=Start;
                Far.mLocation.y+=60;
                Pawn->SetActorTransform(Far);
                Step(21.f/60);
                GAS_CHECK(static_cast<GA_YadoDraw*>(DrawSpec->Instance.get())->HitWindows().Contacts==0);
                GAS_CHECK(Pawn->Stance()->View().ParryOpen);
                Pawn->SetActorTransform(Start);
            }
            if (Mode==0) {
                Step(17.91f/60);
                const auto Body=Pawn->GetActorTransform();
                auto Away=Body;
                Away.mLocation.y+=4;
                Pawn->SetActorTransform(Away);
                EnemyBox->SetTransform(Start);
                GAS_CHECK(!Pawn->Stance()->TryMeleeParry(*Targets[0],""));
                Pawn->SetActorTransform(Body);
                EnemyBox->SetTransform(Body);
                const auto Name=Targets[0]->GetName();
                Targets[0]->SetName("Malenia");
                auto Build=EnemyASC->MakeOutgoingSpec(GE_CharacterBase_Bleed::StaticClass());
                Build.StackCount=90;
                const auto Bleed=EnemyASC->ApplyGameplayEffectSpecToTarget(Build,ASC);
                GAS_CHECK(ASC->GetActiveEffectStackCount(Bleed)==90);
                GAS_CHECK((Melee->*MeleeAccess::Hit())("",1.f,nullptr,0));
                GAS_CHECK(ASC->GetActiveEffectStackCount(Bleed)==0);
                Targets[0]->SetName(Name);
                GAS_CHECK(!Pawn->Stance()->TryMeleeParry(*Targets[0],""));
            } else ASC->ApplyGameplayEffectSpecToSelf(Incoming);
            GAS_CHECK(Gauge->GetHealth()==Before && Gauge->GetSpiritLevel()==1);
            auto* Draw=static_cast<GA_YadoDraw*>(DrawSpec->Instance.get());
            for(int n=0;n<60 && !Draw->HitWindows().Contacts;++n) Step(1.f/120);
            GAS_CHECK(Draw->HitWindows().Contacts==2);
            Step(.98f);
            GAS_CHECK(Health[0]->GetHealth()==500 && Gauge->GetSpirit()==20);
            for(int n=1;n<=6;++n) {
                Step(n==1?.03f:.12f);
                for(int j=0;j<2;++j)
                    GAS_CHECK(std::abs(Health[j]->GetHealth()-(Protected?500.f:500.f-n*42.f*1.1f))<.01f);
                GAS_CHECK(Gauge->GetSpirit()==(Protected?20:50));
            }
            Step(.5f);
            GAS_CHECK(Health[2]->GetHealth()==500);
            GAS_CHECK(std::abs(Health[0]->GetHealth()-(Protected?500.f:222.8f))<.01f);
            Draw->CancelAbility();
            GAS_CHECK(!ASC->HasMatchingGameplayTag(Guard));
            for(int j=0;j<3;++j) {
                if(Protected) UAbilitySystemComponent::Find(Targets[j])->RemoveLooseGameplayTag(Guard);
                Health[j]->SetMaxHealth(100);
                Health[j]->SetHealth(100);
            }
        }
        std::puts("[GAS] Iai PASS delayed six hits, two targets, one reward, protected target");
        Pawn->SetActorTransform(Start);
        Gauge->SetSpiritLevel(0);
        Miss.Variant=155;
        GAS_CHECK(ASC->TryActivateAbility(DrawSpec->Handle,&Miss)==EAbilityActivationResult::Success);
        Step(20.f/60);
        GAS_CHECK(Health[0]->GetHealth()==84 && Pawn->Stance()->View().ParryOpen);
        const auto BeforeBodyHit=Gauge->GetHealth();
        const auto BeforeBodySpirit=Gauge->GetSpirit();
        auto BodyHit=ASC->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
        BodyHit.SetSetByCallerMagnitude(TAG_Data_Damage,10);
        EnemyASC->ApplyGameplayEffectSpecToTarget(BodyHit,ASC);
        GAS_CHECK(Gauge->GetHealth()==BeforeBodyHit && Pawn->Stance()->View().CounterEmpowered);
        GAS_CHECK(!Pawn->Stance()->TryDefend());
        // 155 counter protection lasts until the motion ends.
        const auto CounterGuard=FGameplayTag::Find("State.Hunter.HitProtected");
        GAS_CHECK(ASC->HasMatchingGameplayTag(CounterGuard));
        EnemyASC->ApplyGameplayEffectSpecToTarget(BodyHit,ASC);
        GAS_CHECK(Gauge->GetHealth()==BeforeBodyHit && ASC->HasMatchingGameplayTag(CounterGuard));
        Step(2.f);
        GAS_CHECK(!DrawSpec->Instance->IsActive() && !ASC->HasMatchingGameplayTag(CounterGuard));
        std::puts("[GAS] Counter protection PASS 147/155 until motion end, blocks hit");
        GAS_CHECK(Health[0]->GetHealth()==84 && Health[1]->GetHealth()==84);
        GAS_CHECK(Gauge->GetSpiritLevel()==1 && Gauge->GetSpirit()==BeforeBodySpirit);
        DrawSpec->Instance->CancelAbility();
        // A missed Iai keeps the immediate color reward but grants no hit bonus.
        for (int Frame : {16,21,23}) {
            auto Far=Start;
            Far.mLocation.y+=60;
            Pawn->SetActorTransform(Far);
            Gauge->SetSpirit(0);
            Gauge->SetSpiritLevel(0);
            for(auto* H:Health) H->SetHealth(100);
            auto* Draw=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Yado.Draw"));
            Miss.Variant=155;
            GAS_CHECK(ASC->TryActivateAbility(Draw->Handle,&Miss)==EAbilityActivationResult::Success);
            Step(Frame/60.f);
            GAS_CHECK(Pawn->Stance()->TryDefend()==(Frame<22));
            GAS_CHECK(!Pawn->Stance()->TryDefend());
            Step(1.3f);
            GAS_CHECK(Gauge->GetSpirit()==0 && Gauge->GetSpiritLevel()==(Frame<22?1:0));
            for(auto* H:Health) GAS_CHECK(H->GetHealth()==100);
            Draw->Instance->CancelAbility();
        }
        Pawn->SetActorTransform(Start);
        std::puts("[GAS] Iai PASS early, late, duplicate guard and missed slash");
        Gauge->SetSpirit(SavedGauge);
        Gauge->SetSpiritLevel(SavedLevel);
        Gauge->Loadout=SavedLoadout;
        Miss.Variant=101;
        std::puts("[GAS] Sword skills PASS costs, multi-hit windows, cancel, kick to plunge");
        const auto Protected=FGameplayTag::Find("State.Hunter.HitProtected");
        const auto Contact=ASC->MakeOutgoingSpec(GE_HunterBladeContact::StaticClass());
        GAS_CHECK(Contact.Def && Contact.Def->GameplayCues.size()==1 &&
                  Contact.Def->GameplayCues.front()==FGameplayTag::Find("GameplayCue.Hunter.Contact"));
        for(int ProtectedCount : {2,0,1}) {
            Pawn->SetActorTransform(Start);
            Gauge->SetSpirit(0);
            for(int j=0;j<2;++j) {
                Health[j]->SetHealth(ProtectedCount==1 && j==1 ? 1.f : 100.f);
                if(j<ProtectedCount) UAbilitySystemComponent::Find(Targets[j])->AddLooseGameplayTag(Protected);
            }
            GAS_CHECK(ASC->TryActivateAbility(Basic,&Miss)==EAbilityActivationResult::Success);
            Input.BeginFrame();
            World->Input(Input,1.2f);
            Pawn->Stance()->Tick(1.2f);
            GAS_CHECK(Move->HitWindows().Contacts==2 && Move->HitWindows().NotifyEnds==1);
            GAS_CHECK(Gauge->GetSpirit()==(ProtectedCount==2?0.f:25.f));
            for(int j=0;j<2;++j) {
                GAS_CHECK(j<ProtectedCount ? Health[j]->GetHealth()==100 : Health[j]->GetHealth()<100);
                if(j<ProtectedCount) UAbilitySystemComponent::Find(Targets[j])->RemoveLooseGameplayTag(Protected);
            }
            if(ProtectedCount==1) GAS_CHECK(Health[1]->GetHealth()==0);
            if(ProtectedCount==0) {
                Input.BeginFrame();
                Input.SetKey(Core::EKey::MouseLeft,true);
                World->Input(Input,1.f/60);
                Pawn->Stance()->Tick(1.f/60);
                Input.BeginFrame();
                Input.SetKey(Core::EKey::MouseLeft,false);
                World->Input(Input,1.f/60);
                Pawn->Stance()->Tick(1.f/60);
                // Buffered input is consumed after the recovery pose and end hold.
                for(int n=0;n<120 && Move->IsActive() && Move->HitWindows().Ends;++n) {
                    Input.BeginFrame();
                    World->Input(Input,1.f/60);
                    Pawn->Stance()->Tick(1.f/60);
                }
                GAS_CHECK(Move->IsActive() && !Move->HitWindows().Ends);
                Move->CancelAbility();
            } else Move->CancelAbility();
        }
        std::puts("[GAS] Basic PASS protected contacts, mixed lethal hit, two hits grant spirit once");
        std::puts("[GAS] Blade box PASS state events, hidden box, attachment, displaced box miss");
        {
            auto* Boss=UAbilitySystemComponent::Find(Targets[2]);
            Targets[2]->SetName("Malenia");
            Health[2]->SetPower(10);
            const float SavedHP=Gauge->GetHealth();
            const auto Guard=FGameplayTag::Find("State.Hunter.HitProtected");
            FGameplayTagContainer Cleanup;
            Cleanup.AddTag(Guard);
            Cleanup.AddTag(TAG_Character_State_Stunned);
            ASC->RemoveActiveEffectsWithGrantedTags(Cleanup);
            const float Stamina=Gauge->GetStamina();
            Gauge->SetStamina(30);
            auto* Roll=ASC->FindAbilitySpecByTag(FGameplayTag::Find("Ability.Hunter.Evade"));
            FGameplayEventData Dodge;
            Dodge.Variant=10;
            GAS_CHECK(Roll && ASC->TryActivateAbility(Roll->Handle,&Dodge)==EAbilityActivationResult::Success);
            auto Threshold=Boss->MakeOutgoingSpec(GE_CharacterBase_Bleed::StaticClass());
            Threshold.StackCount=90;
            const auto RollingBleed=Boss->ApplyGameplayEffectSpecToTarget(Threshold,ASC);
            GAS_CHECK(ASC->GetActiveEffectStackCount(RollingBleed)==90);
            GAS_CHECK(ApplyWeaponDamage(*Boss,ASC,1.f));
            GAS_CHECK(Gauge->GetHealth()==SavedHP && !ASC->GetActiveEffectStackCount(RollingBleed) && Roll->Instance->IsActive());
            Roll->Instance->CancelAbility();
            FGameplayTagContainer RollDelay;
            RollDelay.AddTag(FGameplayTag::Find("State.Hunter.StaminaRegenBlocked"));
            ASC->RemoveActiveEffectsWithGrantedTags(RollDelay);
            Gauge->SetStamina(Stamina);
            for(int Mode:{0,1,2,3,4,5}) {
                const bool Protected=Mode==1 || Mode==4;
                const bool Below=Mode>=4;
                const auto Armor=FGameplayTag::Find(Mode==2?"State.Hunter.Yado.Wire.SuperArmor":"State.Hunter.Graji.SuperArmor");
                Gauge->SetHealth(Gauge->GetMaxHealth());
                Health[2]->SetHealth(50);
                auto Build=Boss->MakeOutgoingSpec(GE_CharacterBase_Bleed::StaticClass());
                Build.StackCount=Below?89:90;
                const auto Handle=Boss->ApplyGameplayEffectSpecToTarget(Build,ASC);
                GAS_CHECK(ASC->GetActiveEffectStackCount(Handle)==Build.StackCount);
                if(Protected) ASC->AddLooseGameplayTag(Guard);
                if(Mode==2 || Mode==3) ASC->AddLooseGameplayTag(Armor);
                int Stuns=0;
                auto Listener=ASC->RegisterGameplayTagEvent(TAG_Character_State_Stunned).Add(
                    [&](const FGameplayTag&,Int32 N){ if(N>0) ++Stuns; });
                const bool Consumed=ApplyWeaponDamage(*Boss,ASC,1.f);
                ASC->RegisterGameplayTagEvent(TAG_Character_State_Stunned).Remove(Listener);
                const float Expected=Protected?0.f:10.f+(Below?0.f:.4f*Gauge->GetMaxHealth());
                GAS_CHECK(Consumed || (Protected && Below));
                GAS_CHECK(std::abs(Gauge->GetMaxHealth()-Gauge->GetHealth()-Expected)<.01f);
                GAS_CHECK(Health[2]->GetHealth()==(Protected?50.f:52.5f));
                GAS_CHECK(Stuns==((Mode==0 || Mode==5)?1:0));
                GAS_CHECK(ASC->GetActiveEffectStackCount(Handle)==(Below?(Protected?89:99):0));
                if(Protected) ASC->RemoveLooseGameplayTag(Guard);
                if(Mode==2 || Mode==3) ASC->RemoveLooseGameplayTag(Armor);
                ASC->RemoveActiveGameplayEffect(Handle);
                ASC->RemoveActiveEffectsWithGrantedTags(Cleanup);
            }
            Gauge->SetHealth(SavedHP);
            std::puts("[GAS] Bleed PASS threshold parry, protection, single stun, both armors and base lifesteal");
        }
        for(auto* T:Targets) World->DestroyActor(CoreUObject::MakeObjectRef(T));
        Pawn->SetActorTransform(Start);
        std::puts("[GAS] Sword Notify PASS 101-105, 30/60 Hz, long tick, cancel, evade accepted/low stamina/unplayable, two contacts and one miss");
        return true;
    }

    static bool CheckPlayerTravel(bool Hunter) {
        Asset::FAssetManager Assets{"GTLWeek15Team3Game/Content"};
        if (Hunter && !std::filesystem::exists(Assets.GetContentRoot() / FHunterPose::AssetFolder() / "Hunter_Skeleton.masset")) {
            std::puts("[GAS] Hunter travel SKIP local Hunter assets unavailable");
            return true;
        }
        UGameInstance Session;
        FGameplayTagContainer Cooldown;
        Cooldown.AddTag(TAG_Demo_Cooldown_Attack_Slash);
        const auto Yado = FGameplayTag::Find("Ability.Hunter.Yado");
        FGameplayAbilitySpecHandle Original;
        FActiveGameplayEffectHandle CapturedDeath;
        for (int Scene = 0; Scene < 3; ++Scene) {
            FWorldContext Context{EWorldType::PIE};
            auto* World = Context.GetWorld();
            if (Hunter) World->SetAssets(&Assets);
            auto* PC = static_cast<APlayerController*>(World->SpawnActor(APlayerController::StaticClass()));
            APawn* Initial = nullptr;
            if (Scene != 1) {
                Initial = static_cast<APawn*>(World->SpawnActor(Hunter ? ATestCharacter::StaticClass() : APawn::StaticClass()));
                GAS_CHECK(PC && Initial && PC->Possess(Initial));
            }
            GAS_CHECK(PC && World->BeginPlay());
            auto* State = PC->EnsurePlayerState();
            GAS_CHECK(State);
            auto* ASC = State->GetAbilitySystemComponent();
            GAS_CHECK(ASC && ASC->IsPlaying());
            if (Scene) {
                int RestoreEvents = 0;
                auto& DeathEvents = ASC->GetGameplayEventDelegate(TAG_Event_Death);
                auto Watch = DeathEvents.Add([&](const FGameplayEventData&) { ++RestoreEvents; });
                GAS_CHECK(Session.RestorePlayerState(*State));
                GAS_CHECK(!Session.RestorePlayerState(*State));
                DeathEvents.Remove(Watch);
                GAS_CHECK(RestoreEvents == 0);
            }
            auto Spawn = [&]() {
                return static_cast<APawn*>(World->SpawnActor(Hunter ? ATestCharacter::StaticClass() : APawn::StaticClass()));
            };
            auto* First = Initial ? Initial : Spawn();
            GAS_CHECK(First && PC->Possess(First) && UAbilitySystemComponent::Find(First) == ASC);
            auto* Stats = ASC->InitAttributeSet<UHunterAttributeSet>();
            GAS_CHECK(!ASC->GetAttributeSet<UCharacterBaseAttributeSet>());
            GAS_CHECK(ASC->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute()) == Stats);
            auto* Resources = ASC->InitAttributeSet<UHunterAttributeSet>();
            GAS_CHECK(Stats && Resources);
            auto CheckDeadTravel = [&](bool ReplacePawn) {
                auto& Events = ASC->GetGameplayEventDelegate(TAG_Event_Death);
                int Deaths = 0;
                auto Watch = Events.Add([&](const FGameplayEventData&) { ++Deaths; });
                const auto Handle = Stats->DeathEffect();
                GAS_CHECK(Handle.IsValid() && ASC->GetTagCount(TAG_State_Dead)==1);
                GAS_CHECK(ASC->MakeOutgoingSpec(GE_HunterDead::StaticClass()).Def->DurationPolicy ==
                          EGameplayEffectDurationType::Infinite);
                if (ReplacePawn) {
                    PC->UnPossess();
                    GAS_CHECK(World->DestroyActor(CoreUObject::MakeObjectRef(static_cast<AActor*>(First))));
                    GAS_CHECK(!ASC->GetAvatarActor() && Stats->DeathEffect()==Handle);
                    First = Spawn();
                    GAS_CHECK(First && PC->Possess(First) && UAbilitySystemComponent::Find(First)==ASC);
                } else GAS_CHECK(Handle != CapturedDeath);
                auto* Pawn = static_cast<ATestCharacter*>(First);
                GAS_CHECK(Pawn->Stance() && Pawn->Stance()->Locked() && Stats->GetHealth()==0);
                World->Tick(Core::FTime::FromBase(10.f));
                GAS_CHECK(Stats->DeathEffect()==Handle && ASC->GetTagCount(TAG_State_Dead)==1 && Deaths==0);
                GAS_CHECK(HunterEffects::TryRevive(*ASC) && !HunterEffects::TryRevive(*ASC));
                GAS_CHECK(!Stats->DeathEffect().IsValid() && !ASC->RemoveActiveGameplayEffect(Handle));
                GAS_CHECK(!Pawn->Stance()->Locked() && Stats->GetHealth()==Stats->GetMaxHealth());
                Pawn->GetCharacterMovement()->SetMovementMode(EMovementMode::Walking);
                auto Lethal = ASC->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                Lethal.SetSetByCallerMagnitude(TAG_Data_Damage, Stats->GetMaxHealth());
                ASC->ApplyGameplayEffectSpecToSelf(Lethal);
                ASC->ApplyGameplayEffectSpecToSelf(Lethal);
                Events.Remove(Watch);
                GAS_CHECK(Deaths==1 && ASC->GetTagCount(TAG_State_Dead)==1 && Stats->GetHealth()==0);
                GAS_CHECK(Stats->DeathEffect().IsValid() && Stats->DeathEffect()!=Handle && Pawn->Hunter.DeathFrame()==0);
                CapturedDeath = Stats->DeathEffect();
                std::puts(ReplacePawn ? "[GAS] Hunter dead pawn replacement PASS preserved, revived, died once"
                                      : "[GAS] Hunter dead scene restore PASS restored silently, revived, died once");
                return true;
            };
            auto Attack = [&](Core::EKey Key = Core::EKey::J, bool HoldW = false) {
                Core::FInput Input;
                Input.SetFocused(true);
                Input.SetGameInputEnabled(true);
                Input.BeginFrame();
                if (HoldW) Input.SetKey(Core::EKey::W, true);
                Input.SetKey(Key, true);
                World->Input(Input, 1.f / 60.f);
                return ASC->IsAbilityActive(Yado);
            };
            if (Scene == 2) {
                GAS_CHECK(Stats->GetHealth() == 0 && ASC->HasMatchingGameplayTag(TAG_State_Dead));
                GAS_CHECK(!Hunter || !Attack());
                World->Tick(Core::FTime::FromBase(.5f));
                GAS_CHECK(!Hunter || Resources->GetStamina()==90);
                GAS_CHECK(!Hunter || CheckDeadTravel(false));
                World->EndPlay();
                break;
            }
            if (!Scene) {
                GAS_CHECK(!Hunter || Stats->GetHealth() == 150.f);
                Stats->SetMaxHealth(180.f);
                Stats->SetHealth(75.f);
                GAS_CHECK(ASC->GiveAbility(GA_Demo_MeleeSlash::StaticClass()).IsValid());
                GAS_CHECK(ASC->ApplyGameplayEffectSpecToSelf(ASC->MakeOutgoingSpec(GE_Demo_SlashCooldown::StaticClass())).IsValid());
                World->Tick(Core::FTime::FromBase(1.f));
                Resources->SetSpirit(42.f);
                Resources->SetSpiritLevel(2.f);
                if (Hunter) {
                    GAS_CHECK(CheckSwordWindows(World,static_cast<ATestCharacter*>(First),ASC));
                    Resources->SetSpirit(42.f);
                    Resources->SetStamina(0);
                    GAS_CHECK(Attack());
                    GAS_CHECK(Attack(Core::EKey::I)); // Rejection must preserve the attack.
                    GAS_CHECK(Resources->GetStamina()==0 &&
                        !ASC->HasMatchingGameplayTag(FGameplayTag::Find("State.Hunter.StaminaRegenBlocked")));
                    Resources->SetStamina(100);
                    Resources->SetSpirit(0);
                    GAS_CHECK(!Attack(Core::EKey::I));
                    GAS_CHECK(ASC->IsAbilityActive(FGameplayTag::Find("Ability.Hunter.Evade")));
                    GAS_CHECK(Resources->GetStamina()==70 && Resources->GetSpirit()==0);
                    auto Hit = ASC->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                    Hit.SetSetByCallerMagnitude(TAG_Data_Damage, 20.f);
                    ASC->ApplyGameplayEffectSpecToSelf(Hit);
                    GAS_CHECK(Stats->GetHealth()==75 && Stats->GetDamage()==0);
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(FGameplayTag::Find("State.Hunter.HitProtected")));
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned));
                    Resources->SetSpirit(42);
                    Original = ASC->FindAbilitySpecByTag(Yado)->Handle;
                }
                auto* Second = Spawn();
                GAS_CHECK(Second && PC->Possess(Second));
                GAS_CHECK(!First->GetPlayerState() && ASC->GetAvatarActor() == Second && !ASC->IsAbilityActive(Yado));
                GAS_CHECK(!Hunter || ASC->FindAbilitySpecByTag(Yado)->Handle == Original);
                GAS_CHECK(Session.CapturePlayerState(*State));
                Session.DiscardPlayerState();
                GAS_CHECK(!Session.RestorePlayerState(*State));
            }
            GAS_CHECK(Stats->GetHealth() == 75 && Stats->GetMaxHealth() == 180);
            GAS_CHECK(Resources->GetSpirit() == 42 && Resources->GetSpiritLevel() == 2);
            GAS_CHECK(std::abs(ASC->GetCooldownTimeRemaining(Cooldown) - 2.f) < 0.001f);
            GAS_CHECK(ASC->HasMatchingGameplayTag(TAG_Demo_Cooldown_Attack_Slash));
            const auto Probe = ASC->GiveAbility(GA_Demo_MeleeSlash::StaticClass());
            GAS_CHECK(ASC->TryActivateAbility(Probe) == EAbilityActivationResult::OnCooldown);
            if (Hunter) {
                GAS_CHECK(Resources->GetStamina()==70 && Resources->GetMaxStamina()==100);
                GAS_CHECK(ASC->GetTagCount(FGameplayTag::Find("State.Hunter.StaminaRegen"))==1);
                GAS_CHECK(ASC->HasMatchingGameplayTag(FGameplayTag::Find("State.Hunter.StaminaRegenBlocked")));
                GAS_CHECK(ASC->GetTagCount(TAG_Character_Player) == 1 && Attack());
                GAS_CHECK(!Scene || ASC->FindAbilitySpecByTag(Yado)->Handle != Original);
            }
            if (Scene) {
                World->Tick(Core::FTime::FromBase(2.f));
                GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Demo_Cooldown_Attack_Slash));
                GAS_CHECK(!Hunter || Resources->GetStamina()==90);
                const auto Protection = FGameplayTag::Find("State.Hunter.HitProtected");
                if (Hunter) {
                    auto Hit = ASC->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                    auto Apply = [&] {
                        bool Applied = false;
                        ASC->ApplyGameplayEffectSpecToTarget(Hit, ASC, &Applied);
                        return Applied;
                    };
                    Hit.SetSetByCallerMagnitude(TAG_Data_Damage, 0.f);
                    Apply();
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned));
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(Protection));
                    Hit.SetSetByCallerMagnitude(TAG_Data_Damage, 10.f);
                    const auto Open = FGameplayTag::Find("State.Hunter.EvadeOpen");
                    const auto Evade = FGameplayTag::Find("Ability.Hunter.Evade");
                    const auto Delay = FGameplayTag::Find("State.Hunter.StaminaRegenBlocked");
                    auto Tick = [&](float Seconds) { World->Tick(Core::FTime::FromBase(Seconds)); };
                    // Direct damage cannot miss because of root motion. Start each probe
                    // without hit protection, then check overlap separately.
                    for (bool Hammer : {true, false}) {
                        Attack(Core::EKey::B);
                        GAS_CHECK(static_cast<ATestCharacter*>(First)->Stance()->HammerEquipped()==Hammer);
                        if (Hammer) {
                            const auto Charge = FGameplayTag::Find("Ability.Hunter.Graji.Charge");
                            Resources->SetStamina(29);
                            Attack(Core::EKey::W);
                            GAS_CHECK(ASC->IsAbilityActive(Charge));
                            Attack(Core::EKey::Space, true);
                            GAS_CHECK(ASC->IsAbilityActive(Charge) && Resources->GetStamina()==29);
                            Resources->SetStamina(30);
                            Attack(Core::EKey::Space, true);
                            GAS_CHECK(!ASC->IsAbilityActive(Charge) && ASC->IsAbilityActive(Evade));
                            GAS_CHECK(Resources->GetStamina()==0);
                            Tick(1.1f);
                        }
                        GAS_CHECK(Resources->GetFlaskCharges()==3 && Resources->GetMaxFlaskCharges()==3);
                        Core::FInput Flask;
                        Flask.SetFocused(true);
                        Flask.SetGameInputEnabled(true);
                        auto R = [&](bool Down) {
                            Flask.BeginFrame();
                            Flask.SetKey(Core::EKey::R, Down);
                            World->Input(Flask, 1.f/60.f);
                        };
                        Stats->SetHealth(180);
                        R(true);
                        GAS_CHECK(Resources->GetFlaskCharges()==3);
                        R(false);
                        Stats->SetHealth(75);
                        auto& Charges = ASC->GetGameplayAttributeValueChangeDelegate(Resources->GetFlaskChargesAttribute());
                        bool NestedUse=false;
                        auto Listener=Charges.Add([&](const auto&, float, float) {
                            if (Resources->GetFlaskCharges()==2) NestedUse=HunterEffects::TryUseHealingFlask(*ASC);
                        });
                        R(true);
                        R(true);
                        Charges.Remove(Listener);
                        GAS_CHECK(!NestedUse && Resources->GetFlaskCharges()==2 && Stats->GetHealth()==129);
                        R(false);
                        R(true);
                        GAS_CHECK(Resources->GetFlaskCharges()==1 && Stats->GetHealth()==180);
                        Stats->SetHealth(1);
                        R(false);
                        R(true);
                        R(false);
                        R(true);
                        GAS_CHECK(Resources->GetFlaskCharges()==0 && std::abs(Stats->GetHealth()-55.f)<.001f);
                        Resources->SetFlaskCharges(3);
                        Stats->SetHealth(75);
                        std::printf("[GAS] Hunter %s flask PASS pressed, held, nested, cap, empty\n", Hammer ? "hammer" : "yado");
                        for (int Frame : {-1, 19, 20, 21}) {
                            GAS_CHECK(!ASC->HasMatchingGameplayTag(Protection));
                            Resources->SetStamina(29);
                            Attack(Core::EKey::Space);
                            GAS_CHECK(!ASC->IsAbilityActive(Evade) && Resources->GetStamina()==29);
                            GAS_CHECK(!ASC->HasMatchingGameplayTag(Open) && !ASC->HasMatchingGameplayTag(Delay));
                            if (Frame>=0) {
                                Resources->SetStamina(30);
                                Attack(Core::EKey::Space);
                                GAS_CHECK(ASC->IsAbilityActive(Evade) && Resources->GetStamina()==0);
                                GAS_CHECK(ASC->GetTagCount(Open)==1 && ASC->GetTagCount(Delay)==1);
                                GAS_CHECK(Apply() && Stats->GetHealth()==75);
                                Resources->SetStamina(60);
                                Attack(Core::EKey::Space);
                                GAS_CHECK(Resources->GetStamina()==60 && ASC->GetTagCount(Open)==1);
                                Tick(Frame/60.f);
                            }
                            GAS_CHECK(Apply());
                            const bool Avoided = Frame==19;
                            GAS_CHECK(Stats->GetHealth()==(Avoided ? 75 : 65));
                            GAS_CHECK(ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned)==!Avoided);
                            GAS_CHECK(ASC->HasMatchingGameplayTag(Protection)==!Avoided);
                            if (Avoided) {
                                GAS_CHECK(Apply() && Stats->GetHealth()==75);
                                Attack(Core::EKey::B);
                                GAS_CHECK(!ASC->HasMatchingGameplayTag(Open) && !ASC->IsAbilityActive(Evade));
                                Attack(Core::EKey::B);
                            } else if (Frame==-1) {
                                GAS_CHECK(HunterEffects::TryUseHealingFlask(*ASC));
                                GAS_CHECK(Resources->GetFlaskCharges()==2 && Stats->GetHealth()==119 &&
                                    ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned));
                                // Protection ends with the stun, so the evade window alone avoids this hit.
                                Tick(.5f);
                                GAS_CHECK(!ASC->HasMatchingGameplayTag(Protection));
                                Resources->SetStamina(30);
                                Attack(Core::EKey::Space);
                                GAS_CHECK(ASC->HasMatchingGameplayTag(Open) && Apply() && Stats->GetHealth()==119);
                                GAS_CHECK(HunterEffects::TryUseHealingFlask(*ASC));
                                GAS_CHECK(Resources->GetFlaskCharges()==1 && Stats->GetHealth()==173 &&
                                    ASC->HasMatchingGameplayTag(Open));
                                Resources->SetFlaskCharges(3);
                                Stats->SetHealth(65);
                                Tick(.35f);
                                GAS_CHECK(!ASC->HasMatchingGameplayTag(Open) && Apply() && Stats->GetHealth()==55);
                            }
                            Tick(1.1f);
                            GAS_CHECK(!ASC->HasMatchingGameplayTag(Open) && !ASC->IsAbilityActive(Evade));
                            Stats->SetHealth(75);
                        }
                        std::printf("[GAS] Hunter %s evade PASS cost, boundary, overlap, swap\n", Hammer ? "hammer" : "yado");
                    }
                    Resources->SetStamina(90);
                    Resources->SetSpirit(42);
                    Resources->SetSpiritLevel(2);
                    auto& Changes = ASC->GetGameplayAttributeValueChangeDelegate(Stats->GetHealthAttribute());
                    GAS_CHECK(ASC->IsAbilityActive(Yado) || Attack());
                    int Count = 0;
                    auto Nested = Changes.Add([&](const auto&, float, float) { if (++Count == 1) Apply(); });
                    GAS_CHECK(Apply());
                    Changes.Remove(Nested);
                    GAS_CHECK(!ASC->IsAbilityActive(Yado));
                    int DamageWrites = 0;
                    auto& DamageChanges = ASC->GetGameplayAttributeValueChangeDelegate(Stats->GetDamageAttribute());
                    auto Watch = DamageChanges.Add([&](const auto&, float, float) { ++DamageWrites; });
                    GAS_CHECK(!Apply());
                    GAS_CHECK(Count == 1 && Stats->GetHealth() == 65 && ASC->GetTagCount(Protection) == 1);
                    auto* Stance = static_cast<ATestCharacter*>(First)->Stance();
                    GAS_CHECK(Stance && Stance->Locked() && ASC->GetTagCount(TAG_Character_State_Stunned) == 1);
                    const auto Stun = ASC->MakeOutgoingSpec(GE_HunterHitStun::StaticClass());
                    GAS_CHECK(Stun.IsValid() && Stun.Def->GrantedTags.HasTagExact(TAG_Character_State_Stunned));
                    GAS_CHECK(Stance->IsActive());
                    // Protection lasts exactly as long as the hit reaction stun.
                    World->Tick(Core::FTime::FromBase(.44f));
                    Hit.SetSetByCallerMagnitude(TAG_Data_Damage, 100.f);
                    GAS_CHECK(!Apply() && DamageWrites == 0);
                    GAS_CHECK(Stats->GetHealth() == 65 && Stats->GetDamage() == 0);
                    GAS_CHECK(Stance->Locked() && ASC->GetTagCount(TAG_Character_State_Stunned) == 1);
                    GAS_CHECK(ASC->GetTagCount(Protection) == 1);
                    World->Tick(Core::FTime::FromBase(.01f));
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned) && !Stance->Locked());
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(Protection));
                    Hit.SetSetByCallerMagnitude(TAG_Data_Damage, 10.f);
                    GAS_CHECK(Apply() && DamageWrites > 0);
                    DamageChanges.Remove(Watch);
                    GAS_CHECK(Stats->GetHealth() == 55);
                    GAS_CHECK(Stance->Locked() && ASC->GetTagCount(TAG_Character_State_Stunned) == 1);
                    GAS_CHECK(ASC->GetTagCount(Protection) == 1);
                    World->Tick(Core::FTime::FromBase(.46f));
                    GAS_CHECK(Apply());
                    GAS_CHECK(Stats->GetHealth() == 45);
                    World->Tick(Core::FTime::FromBase(1.f));
                    // Boss arena: no protection, every hit restarts the same .45 stun.
                    const auto NoProtection = FGameplayTag::Find("State.Hunter.HitProtectionDisabled");
                    HunterEffects::DisableHitProtection(*ASC);
                    HunterEffects::DisableHitProtection(*ASC);
                    GAS_CHECK(ASC->GetTagCount(NoProtection) == 1);
                    int Reactions = 0;
                    auto& StunEvents = ASC->RegisterGameplayTagEvent(TAG_Character_State_Stunned);
                    const auto CountStun = StunEvents.Add([&](const FGameplayTag&, Int32 Stuns) { Reactions += Stuns > 0; });
                    GAS_CHECK(Apply() && Stats->GetHealth() == 35 && !ASC->HasMatchingGameplayTag(Protection));
                    GAS_CHECK(Stance->Locked() && ASC->GetTagCount(TAG_Character_State_Stunned) == 1);
                    World->Tick(Core::FTime::FromBase(.2f));
                    GAS_CHECK(Apply() && Stats->GetHealth() == 25 && !ASC->HasMatchingGameplayTag(Protection));
                    GAS_CHECK(Reactions == 2 && ASC->GetTagCount(TAG_Character_State_Stunned) == 1);
                    World->Tick(Core::FTime::FromBase(.44f));
                    GAS_CHECK(Stance->Locked() && ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned));
                    World->Tick(Core::FTime::FromBase(.01f));
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned) && !Stance->Locked());
                    StunEvents.Remove(CountStun);
                    ASC->RemoveLooseGameplayTag(NoProtection);
                    GAS_CHECK(!ASC->HasMatchingGameplayTag(NoProtection));
                    Stats->SetHealth(45.f);
                    World->Tick(Core::FTime::FromBase(1.f));
                    Resources->SetStamina(90.f);
                    std::puts("[GAS] Hunter hit stun PASS lock, .44/.45, recovery, re-hit");
                    std::puts("[GAS] Hunter hit protection PASS nested, same tick, ends with stun .44/.45, boss arena re-hit");
                    auto* Pawn = static_cast<ATestCharacter*>(First);
                    auto* Movement = Pawn->GetCharacterMovement();
                    Hit.SetSetByCallerMagnitude(TAG_Data_Damage, 200.f);
                    for (int Hz : {60,30}) {
                        Movement->SetMovementMode(EMovementMode::Walking);
                        GAS_CHECK(Stance->HammerEquipped() == (Hz == 30));
                        const auto Charge = FGameplayTag::Find("Ability.Hunter.Graji.Charge");
                        if (Hz == 30) {
                            Stance->Action(ECombatAction::Weapon,ECombatEdge::Press,{});
                            GAS_CHECK(ASC->IsAbilityActive(Charge));
                        }
                        else GAS_CHECK(Attack());
                        const auto Life = Stance->LifeSerial();
                        if (Hz==60) {
                            auto& Charges = ASC->GetGameplayAttributeValueChangeDelegate(Resources->GetFlaskChargesAttribute());
                            auto Lethal = Charges.Add([&](const auto&, float, float) { Apply(); });
                            GAS_CHECK(HunterEffects::TryUseHealingFlask(*ASC));
                            Charges.Remove(Lethal);
                            GAS_CHECK(Stats->GetHealth()==0 && Resources->GetFlaskCharges()==2);
                            Resources->SetFlaskCharges(3);
                        }
                        GAS_CHECK(Apply() && Apply());
                        GAS_CHECK(Stance->LifeSerial()==Life+1 && !ASC->IsAbilityActive(Charge) && !ASC->IsAbilityActive(Yado));
                        GAS_CHECK(Pawn->Hunter.DeathFrame() == 0 && Stance->Locked());
                        Attack(Core::EKey::R);
                        GAS_CHECK(!HunterEffects::TryUseHealingFlask(*ASC) && Stats->GetHealth()==0 &&
                            Resources->GetFlaskCharges()==3);
                        for (int i=0; i<Hz; ++i) Stance->Tick(1.f/Hz);
                        GAS_CHECK(Apply() && std::abs(Pawn->Hunter.DeathFrame()-60.f)<.001f);
                        Stance->Tick(4.f);
                        FTransform Final[135], Held;
                        GAS_CHECK(Pawn->Hunter.DeathFrame()==214);
                        for (int i=0; i<135; ++i)
                            GAS_CHECK(Pawn->GetMesh()->GetBoneWorldTransform(i,Final[i]));
                        GAS_CHECK(!Pawn->Hunter.Play(1));
                        World->Tick(Core::FTime::FromBase(5.1f));
                        for (int i=0; i<135; ++i) {
                            GAS_CHECK(Pawn->GetMesh()->GetBoneWorldTransform(i,Held));
                            for (auto P : {FVector{},FVector{1,0,0},FVector{0,1,0},FVector{0,0,1}})
                                GAS_CHECK((Held.TransformPosition(P)-Final[i].TransformPosition(P)).Length()<.0001f);
                        }
                        ASC->ApplyGameplayEffectSpecToSelf(ASC->MakeOutgoingSpec(GE_HunterHitProtection::StaticClass()));
                        GAS_CHECK(ASC->HasMatchingGameplayTag(Protection));
                        GAS_CHECK(HunterEffects::TryRevive(*ASC) && !HunterEffects::TryRevive(*ASC));
                        GAS_CHECK(!ASC->HasMatchingGameplayTag(Protection) && Stance->HammerEquipped()==(Hz==30));
                        GAS_CHECK(Stats->GetHealth()==180 && Pawn->Hunter.DeathFrame()<0 &&
                                  Movement->IsMovingOnGround() && !Stance->Locked());
                        Stance->Action(ECombatAction::Equip,ECombatEdge::Press,{});
                    }
                    Movement->SetMovementMode(EMovementMode::Falling);
                    GAS_CHECK(Apply() && Pawn->Hunter.DeathFrame()<0 && HunterEffects::TryRevive(*ASC));
                    Stats->SetHealth(45.f);
                    Resources->SetStamina(90.f);
                    std::puts("[GAS] Hunter death PASS both weapons, 30/60 Hz, final hold, revive, airborne");
                }
                auto Damage = ASC->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                Damage.SetSetByCallerMagnitude(TAG_Data_Damage, 100.f);
                bool AvatarDeath = false;
                auto& Events = ASC->GetGameplayEventDelegate(TAG_Event_Death);
                const auto Listener = Events.Add([&](const FGameplayEventData& Event) {
                    AvatarDeath = Event.Target.Get() == First && Event.Instigator.Get() == First;
                });
                ASC->ApplyGameplayEffectSpecToSelf(Damage);
                Events.Remove(Listener);
                GAS_CHECK(AvatarDeath);
                GAS_CHECK(!Hunter || CheckDeadTravel(true));
                GAS_CHECK(!Hunter || !ASC->HasMatchingGameplayTag(Protection));
                GAS_CHECK(!Hunter || !ASC->HasMatchingGameplayTag(TAG_Character_State_Stunned));
            }
            GAS_CHECK(Session.CapturePlayerState(*State));
            World->EndPlay();
        }
        if (Hunter) std::puts("[GAS] Hunter stamina PASS rejected evade preserves attack, 100->70->90, dead stops regen");
        std::puts(Hunter ? "[GAS] Hunter travel PASS J -> GA_Yado on replacement and restored pawn"
                         : "[GAS] Player travel PASS HP 75/180 Spirit 42/2 cooldown 3->2->0 dead HP 0");
        return true;
    }

    bool RunGASGraphChecks();
    bool RunGASLifetimeChecks();
    bool RunGASCueChecks();
    bool RunGASAudioChecks();

    static bool CheckPlayerStartCameraCollision() {
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        auto* Start = World->SpawnActor(APlayerStart::StaticClass());
        GAS_CHECK(Start);
        const FVector Origin = Start->GetActorLocation() + FVector{2.f, 0.05f, 0.1f};
        const FVector Back{-1.f, 0.f, 0.f};
        GAS_CHECK(World->Raycast(Origin, Back, nullptr).mActor.Get() == Start);
        GAS_CHECK(!World->Raycast(Origin, Back, nullptr, [](const AActor& Actor) {
            return Actor.BlocksCameraCollision();
        }).mActor.IsValid());
        std::puts("[GAS] Player start PASS pickable marker does not block camera");
        return true;
    }

    bool RunGASSelfTests() {
        if (!CheckPlayerStartCameraCollision()) return false;
        return RunGameplayTagSelfTest() && CheckAttributeChanges() && CheckInstant() && CheckInstant() &&
               CheckStaminaClock() && CheckPlayerTravel(false) && CheckPlayerTravel(true) && CheckCharacterBase() && RunLuaGASChecks() && CheckDamageWithHealthModifier() && CheckAggregation() && CheckEffectClock(60) && CheckEffectClock(64) && CheckEffectPolicies() &&
               CheckAbility(60) && CheckAbility(64) && CheckDeath() && RunGASGraphChecks() &&
               RunGASLifetimeChecks() && RunGASCueChecks() && RunGASAudioChecks();
    }
}

#endif
