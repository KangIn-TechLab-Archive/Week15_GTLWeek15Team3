#ifdef _DEBUG

#include "Asset/Animation/UAnimGraph.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Asset/FAssetManager.h"
#include "Core/Input.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/APlayerController.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/Examples/GE_Demo.h"
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/Animation/FAnimNode_StateMachine.h"
#include "Engine/Animation/UAnimGraphInstance.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Particles/ParticleAssets.h"
#include "Engine/FWorldContext.h"
#include "Engine/UWorld.h"
#include <cstdio>

#define GRAPH_CHECK(Expr) do { if (!(Expr)) { std::printf("[GAS] graph FAIL %d: %s\n", __LINE__, #Expr); return false; } } while (false)

namespace Engine {
    namespace {
        // The private cache and event trace outlive the PIE world. Never save assets or scenes.
        struct FGraphFixture {
            Asset::FAssetManager Assets{"Templates/ThirdPerson/Content"};
            Core::FString Events;
            Core::FString EndReasons; // N = normal, C = cancelled
            FWorldContext Context{EWorldType::PIE};
            UWorld* World = Context.GetWorld();
            UAbilitySystemComponent* ASC{};
            UDemoAttributeSet* Stats{};
            UDemoAttributeSet* EnemyStats{};
            UAnimGraphInstance* Graph{};
            FAnimNode_StateMachine* Machine{};
            static constexpr float Dt = 1.f / 64.f;

            ATestCharacter* Spawn(const FVector& At) {
                auto* Actor = CoreUObject::Cast<ATestCharacter>(World->SpawnActor(ATestCharacter::StaticClass()));
                if (!Actor || !Actor->GetCharacterMovement()) return nullptr;
                Actor->SetActorLocation(At);
                Actor->GetCharacterMovement()->SetGravityScale(0.f);
                return Actor;
            }

            static UDemoAttributeSet* Attributes(ATestCharacter* Actor) {
                auto* Component = UAbilitySystemComponent::Find(Actor);
                return Component ? Component->GetAttributeSet<UDemoAttributeSet>() : nullptr;
            }

            bool Start(bool Lab = false, bool EnableKeys = true) {
                GRAPH_CHECK(World);
                RegisterParticleAssetTypes(Assets);
                World->SetAssets(&Assets);
                auto* Player = Spawn({0.f, 0.f, 0.f});
                if (Player) Player->mEnableGASPlayerLab = EnableKeys;
                if (Lab && Player) {
                    Player->SetAutoPossessPlayer(true);
                    GRAPH_CHECK(Player->SetDefaultAnimGraphPath("GASDemo/AG_Combat.masset"));
                }
                auto* Enemy = Spawn({1.2f, 0.f, 0.f});
                auto* Controller = CoreUObject::Cast<APlayerController>(World->SpawnActor(APlayerController::StaticClass()));
                GRAPH_CHECK(Player && Enemy && Controller && World->BeginPlay());
                GRAPH_CHECK(World->GetFirstPlayerController() == Controller && Controller->Possess(Player));
                ASC = UAbilitySystemComponent::Find(Player);
                Stats = Attributes(Player);
                EnemyStats = Attributes(Enemy);
                GRAPH_CHECK(ASC && Stats && EnemyStats && Player->GetMesh()->GetSkeletalMesh());
                GRAPH_CHECK(ASC->GetAvatarActor() == Player);
                GRAPH_CHECK((ASC->GetOwner() != Player) == EnableKeys);
                Graph = CoreUObject::Cast<UAnimGraphInstance>(Player->GetMesh()->GetAnimInstance());
                GRAPH_CHECK(Graph && Graph->GetRootNode() && Graph->GetRootNode()->GetNodeType() == "State Machine");
                Machine = static_cast<FAnimNode_StateMachine*>(Graph->GetRootNode());
                const auto* Slash = ASC->FindAbilitySpecByTag(TAG_Demo_Ability_Attack_Melee);
                GRAPH_CHECK(Slash);
                ASC->mOnAbilityEnded.Add([this, Handle = Slash->Handle](FGameplayAbilitySpecHandle Ended, bool Cancelled) {
                    if (Ended == Handle) EndReasons += Cancelled ? 'C' : 'N';
                });
                for (FGameplayTag Tag : {FGameplayTag(TAG_Demo_Event_Attack_Start), FGameplayTag(TAG_Demo_Event_Attack_Hit),
                                         FGameplayTag(TAG_Demo_Event_Attack_End)}) {
                    ASC->GetGameplayEventDelegate(Tag).Add([this](const FGameplayEventData& Data) {
                        if (Data.EventTag == TAG_Demo_Event_Attack_Start) Events += 'S';
                        if (Data.EventTag == TAG_Demo_Event_Attack_Hit) Events += 'H';
                        if (Data.EventTag == TAG_Demo_Event_Attack_End) Events += 'E';
                    });
                }
                return true;
            }

            bool Press(Core::EKey Key) {
                Core::FInput Input;
                Input.SetFocused(true);
                Input.SetGameInputEnabled(true);
                Input.BeginFrame();
                Input.SetKey(Key, true);
                return World->Input(Input, Dt);
            }

            bool Tick(int Frames) {
                while (Frames-- > 0) {
                    if (!World->Tick(Core::FTime::FromBase(Dt))) return false;
                }
                return true;
            }

            bool IsMoving() const { return Machine->GetCurrentState() == 0 && Machine->GetTargetState() == -1; }
            bool IsSlashClosed() const {
                return !ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking) &&
                       !ASC->HasMatchingGameplayTag(TAG_Demo_State_AttackWindow) && !Graph->GetBoolVariable("WantsAttack");
            }
        };

        bool CheckSlashAndStun() {
            FGraphFixture Test;
            GRAPH_CHECK(Test.Start());
            auto* Distant = Test.Attributes(Test.Spawn({2.5f, 0.f, 0.f}));
            auto* Behind = Test.Attributes(Test.Spawn({-1.2f, 0.f, 0.f}));
            GRAPH_CHECK(Distant && Behind && Test.Press(Core::EKey::F));
            GRAPH_CHECK(Test.Graph->GetBoolVariable("WantsAttack") && Test.Stats->GetMana() == 20);
            GRAPH_CHECK(Test.Tick(32) && Test.Events == "SH" && Test.EnemyStats->GetHealth() == 80);
            GRAPH_CHECK(!Test.Graph->GetBoolVariable("WantsAttack"));
            auto* Cues = Test.World->GetSubsystem<UGameplayCueManager>();
            auto* Audio = Test.World->GetSubsystem<UAudioSubsystem>();
            GRAPH_CHECK(Cues && Audio && Cues->GetBurstParticleCount() == 1 && Audio->GetActiveSoundCount() == 1);
            Test.ASC->HandleAnimNotify("Demo.Event.Attack.Hit"); // Deliberate duplicate between Start and End.
            GRAPH_CHECK(Test.Tick(96) && Test.IsMoving() && Test.Events == "SHHE");
            GRAPH_CHECK(Test.IsSlashClosed() && Test.EndReasons == "N");
            GRAPH_CHECK(Test.EnemyStats->GetHealth() == 80 && Distant->GetHealth() == 100 && Behind->GetHealth() == 100);
            GRAPH_CHECK(Test.ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee) == EAbilityActivationResult::OnCooldown);
            auto* LabPawn = CoreUObject::Cast<ATestCharacter>(Test.ASC->GetAvatarActor());
            GRAPH_CHECK(LabPawn);
            auto* PC = LabPawn->GetWorld()->GetFirstPlayerController();
            PC->UnPossess();
            GRAPH_CHECK(PC->Possess(LabPawn));
            GRAPH_CHECK(UAbilitySystemComponent::Find(LabPawn) == Test.ASC);
            GRAPH_CHECK(Test.ASC->GetAttributeSet<UDemoAttributeSet>() == Test.Stats && Test.Stats->GetMana() == 20);
            GRAPH_CHECK(Test.ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee) == EAbilityActivationResult::OnCooldown);
            std::puts("[GAS] Lab PlayerState PASS repossess: same ASC/Set, Mana=20, OnCooldown");
            std::puts("[GAS] T5 PASS F -> Demo.Event.Attack.Start -> Hit -> [injected Hit] -> End, HP front=80 far=100 behind=100, Mana=20 OnCooldown");

            Test.Events.clear();
            GRAPH_CHECK(Test.Tick(64) && Test.Press(Core::EKey::F));
            GRAPH_CHECK(Test.Tick(8) && Test.Events == "S" && Test.Press(static_cast<Core::EKey>('2')));
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_Demo_State_Stunned) && Test.IsSlashClosed() && Test.EndReasons == "NC");
            GRAPH_CHECK(Test.Tick(24) && Test.Machine->GetCurrentState() == 2);
            GRAPH_CHECK(Test.Graph->GetBoolVariable("WantsHit") && Test.Graph->GetFloatVariable("HitClip") == 7.f);
            GRAPH_CHECK(Test.Tick(96) && Test.Events == "S" && Test.IsMoving());
            GRAPH_CHECK(Test.Stats->GetMana() == 10 && Test.EnemyStats->GetHealth() == 80);
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_Demo_Cooldown_Attack_Slash));
            std::puts("[GAS] T3 PASS Start -> 2 (cancel) -> Hit Reaction -> Movement; no hit, cost and cooldown retained");
            return true;
        }

        bool CheckPlayerLabInputs() {
            for (bool Enabled : {false, true}) {
                FGraphFixture T;
                // Disabled on the Lab graph, enabled on the regular graph.
                GRAPH_CHECK(T.Start(!Enabled, Enabled));
                auto Key = [&](char K) { return T.Press(static_cast<Core::EKey>(K)); };
                int Changes = 0;
                auto& Changed = T.ASC->GetGameplayAttributeValueChangeDelegate(UDemoAttributeSet::GetAttackPowerAttribute());
                const auto Observer = Changed.Add([&](const FGameplayAttribute&, float, float) { ++Changes; });
                if (!Enabled) {
                    for (char K = '0'; K <= '9'; ++K) GRAPH_CHECK(Key(K));
                    GRAPH_CHECK(!T.ASC->FindAbilitySpecByTag(TAG_Demo_Ability_Recover));
                    GRAPH_CHECK(!T.ASC->HasMatchingGameplayTag(TAG_Demo_State_Stunned) &&
                                !T.ASC->HasMatchingGameplayTag(TAG_Demo_State_Sealed) && Changes == 0);
                } else {
                    GRAPH_CHECK(Key('1') && T.Stats->GetAttackPower() == 30);
                    Changes = 0;
                    GRAPH_CHECK(Key('0') && Key('3') && Changes == 0);
                    GRAPH_CHECK(T.Tick(330) && T.Stats->GetAttackPower() == 20);
                    GRAPH_CHECK(Key('4') && T.Stats->GetAttackPower() == 25);
                    Changes = 0;
                    GRAPH_CHECK(Key('0') && Key('3') && Changes == 0);
                    T.Stats->SetMana(10);
                    GRAPH_CHECK(Key('5') && T.Tick(66) && T.Stats->GetMana() == 15);
                    GRAPH_CHECK(Key('6') && T.Tick(150) && T.Stats->GetMana() == 15);
                    GRAPH_CHECK(T.Stats->GetAttackPower() == 25 && T.ASC->GetTagCount(TAG_Demo_State_Focus) == 1);
                }
                Changed.Remove(Observer);
            }
            std::puts("[GAS] Lab inputs PASS opt-in, graph independence, PowerUp/Focus guards, Recovery-only removal");
            return true;
        }

        bool CheckPlayerLab() {
            FGraphFixture T;
            GRAPH_CHECK(T.Start(true));
            auto Key = [&](char K) { return T.Press(static_cast<Core::EKey>(K)); };
            auto Recover = [&] { return T.ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Recover); };
            GRAPH_CHECK(Recover() == EAbilityActivationResult::TagsMissing);
            GRAPH_CHECK(Key('3') && T.Stats->GetAttackPower() == 20);
            GRAPH_CHECK(Key('0') && T.Stats->GetAttackPower() == 20 && T.ASC->GetTagCount(TAG_Demo_State_Focus) == 0);
            GRAPH_CHECK(Key('9') && Key('4') && T.Stats->GetAttackPower() == 20);
            GRAPH_CHECK(Key('9') && T.ASC->GetTagCount(TAG_Demo_State_Sealed) == 2 && Key('9'));
            GRAPH_CHECK(Key('4') && Key('4') && Key('4') && Key('4') && T.Stats->GetAttackPower() == 35);
            GRAPH_CHECK(T.ASC->GetTagCount(TAG_Demo_State_Focus) == 1);
            GRAPH_CHECK(Key('7') && Recover() == EAbilityActivationResult::NotGranted && Key('7'));
            GRAPH_CHECK(T.Press(Core::EKey::F) && T.Tick(8) && Key('5') && T.IsSlashClosed());
            GRAPH_CHECK(T.Stats->GetMana() == 20 && T.ASC->HasMatchingGameplayTag(TAG_Demo_State_Recovering));
            GRAPH_CHECK(!T.ASC->HasMatchingGameplayTag(TAG_Demo_Effect_Recovery));
            GRAPH_CHECK(T.Tick(67) && T.Stats->GetMana() == 25 && T.EnemyStats->GetHealth() == 100);
            GRAPH_CHECK(T.Tick(145) && T.Stats->GetMana() == 30 && !T.ASC->HasMatchingGameplayTag(TAG_Demo_State_Recovering));
            GRAPH_CHECK(Key('5') && T.ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee) == EAbilityActivationResult::TagsBlocked);
            GRAPH_CHECK(Key('6') && T.Stats->GetAttackPower() == 35 && !T.ASC->HasMatchingGameplayTag(TAG_Demo_State_Recovering));
            GRAPH_CHECK(Key('8') && T.EnemyStats->GetHealth() == 100 && T.Stats->GetMana() == 30);
            std::puts("[GAS] Player Lab PASS keys 3-9, stack cap, requirements, cancel, periodic execution, dispel");
            return true;
        }

        bool CheckLateNotifies() {
            FGraphFixture Test;
            // Move Hit past stun expiry and keep the old clip blending across both Hit and End.
            Core::FString Error;
            auto* Graph = Test.Assets.LoadAnimGraph("Animation/AG_ThirdPerson.masset", Error);
            auto* Sequence = Test.Assets.LoadAnimSequence(
                "Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Sword_Attack.masset", Error);
            GRAPH_CHECK(Graph && Sequence && Graph->FindStateMachine(0));
            auto* Entry = Graph->FindStateMachine(0)->FindTransition(18);
            GRAPH_CHECK(Entry && Entry->mFromState == 0 && Entry->mToState == 5);
            Entry->mDuration = Core::FTime::FromBase(1.6f);
            auto Notifies = Sequence->GetNotifies();
            GRAPH_CHECK(Notifies.size() == 3 && Notifies[1].mName == "Demo.Event.Attack.Hit");
            Notifies[1].mTime = 1.25;
            GRAPH_CHECK(Sequence->SetNotifies(std::move(Notifies), Error));
            GRAPH_CHECK(Test.Start() && Test.Press(Core::EKey::F) && Test.Tick(8));
            GRAPH_CHECK(Test.Events == "S" && Test.Press(static_cast<Core::EKey>('2')) && Test.Tick(64));
            GRAPH_CHECK(!Test.ASC->HasMatchingGameplayTag(TAG_Demo_State_Stunned));
            // Production cooldown lasts 3s. Dispel it explicitly to stress an early restart.
            FGameplayTagContainer Cooldown;
            Cooldown.AddTag(TAG_Demo_Cooldown_Attack_Slash);
            GRAPH_CHECK(Test.ASC->RemoveActiveEffectsWithGrantedTags(Cooldown) == 1);
            GRAPH_CHECK(Test.Press(Core::EKey::F) && Test.Tick(27));
            GRAPH_CHECK(Test.Events == "SHE" && Test.Machine->GetTargetState() == 5);
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking) && Test.EnemyStats->GetHealth() == 100);
            GRAPH_CHECK(Test.Tick(160) && Test.Events == "SHESHE" && Test.IsMoving());
            GRAPH_CHECK(Test.IsSlashClosed() && Test.EndReasons == "CN");
            GRAPH_CHECK(Test.EnemyStats->GetHealth() == 80 && Test.Stats->GetMana() == 10);
            std::puts("[GAS] T4 PASS blended A.Hit/A.End while B waits: HP=100; B.Start -> Hit -> End: HP=80");
            return true;
        }

        bool CheckAttackWindow() {
            FGraphFixture Test;
            GRAPH_CHECK(Test.Start());
            const auto Window = Test.ASC->MakeOutgoingSpec(GE_Demo_AttackWindow::StaticClass());
            GRAPH_CHECK(Window.IsValid() && Window.Def->GrantedTags.HasTagExact(TAG_Demo_State_AttackWindow));

            // Keep WantsAttack writable, but misbind the transition in this fixture's private graph.
            Core::FString Error;
            auto* Asset = Test.Assets.LoadAnimGraph("Animation/AG_ThirdPerson.masset", Error);
            GRAPH_CHECK(Asset && Asset->FindStateMachine(0));
            auto* Machine = Asset->FindStateMachine(0);
            auto* Entry = Machine->FindTransition(18);
            GRAPH_CHECK(Entry && Entry->mFromState == 0 && Entry->mToState == 5);
            auto* Rule = Entry->mRule.FindNode(0);
            GRAPH_CHECK(Rule && Rule->mName == "WantsAttack");
            Rule->mName = "WantsAction";
            Test.Machine->Configure(*Machine);
            GRAPH_CHECK(Test.Press(Core::EKey::F) && Test.Tick(159)); // 1 frame before 2.5s
            GRAPH_CHECK(Test.IsMoving() && Test.Events.empty() && Test.EndReasons.empty());
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_Demo_State_AttackWindow) && Test.Graph->GetBoolVariable("WantsAttack"));
            GRAPH_CHECK(Test.Tick(1) && Test.IsSlashClosed() && Test.EndReasons == "C");
            GRAPH_CHECK(Test.Stats->GetMana() == 20 && Test.EnemyStats->GetHealth() == 100);
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_Demo_Cooldown_Attack_Slash));

            GRAPH_CHECK(Test.Tick(32) && !Test.ASC->HasMatchingGameplayTag(TAG_Demo_Cooldown_Attack_Slash));
            Rule->mName = "WantsAttack";
            Test.Machine->Configure(*Machine);
            GRAPH_CHECK(Test.Press(Core::EKey::F) && Test.Tick(192));
            GRAPH_CHECK(Test.Events == "SHE" && Test.EndReasons == "CN" && Test.IsSlashClosed());
            GRAPH_CHECK(Test.Stats->GetMana() == 10 && Test.EnemyStats->GetHealth() == 80);

            // Missing End after a real Hit must cancel exactly once without undoing damage.
            auto* Sequence = Test.Assets.LoadAnimSequence(
                "Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Sword_Attack.masset", Error);
            GRAPH_CHECK(Sequence);
            auto Notifies = Sequence->GetNotifies();
            GRAPH_CHECK(Notifies.size() == 3 && Notifies.back().mName == "Demo.Event.Attack.End");
            Notifies.pop_back();
            GRAPH_CHECK(Sequence->SetNotifies(std::move(Notifies), Error));
            Test.Events.clear();
            GRAPH_CHECK(Test.Press(Core::EKey::F) && Test.Tick(159));
            GRAPH_CHECK(Test.Events == "SH" && Test.EndReasons == "CN" && Test.IsMoving());
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking) && Test.EnemyStats->GetHealth() == 60);
            GRAPH_CHECK(Test.Tick(2) && Test.IsSlashClosed() && Test.EndReasons == "CNC");
            GRAPH_CHECK(Test.EnemyStats->GetHealth() == 60 && Test.Stats->GetMana() == 0);
            std::puts("[GAS] AttackWindow PASS blocked entry: cancel at 2.5s; graph repaired at 3s: F -> SHE normal; missing End: SH -> cancel, HP=60");
            return true;
        }
    }

    bool RunGASGraphChecks() {
        return CheckPlayerLabInputs() && CheckPlayerLab() && CheckSlashAndStun() && CheckLateNotifies() && CheckAttackWindow();
    }
}
#endif
