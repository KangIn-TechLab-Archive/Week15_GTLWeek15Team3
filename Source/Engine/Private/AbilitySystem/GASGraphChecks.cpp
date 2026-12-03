#ifdef _DEBUG

#include "Asset/Animation/UAnimGraph.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Asset/FAssetManager.h"
#include "Core/Input.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/APlayerController.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"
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
            FWorldContext Context{EWorldType::PIE};
            UWorld* World = Context.GetWorld();
            UAbilitySystemComponent* ASC{};
            UCombatAttributeSet* Stats{};
            UCombatAttributeSet* EnemyStats{};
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

            static UCombatAttributeSet* Attributes(ATestCharacter* Actor) {
                auto* Component = UAbilitySystemComponent::Find(Actor);
                return Component ? Component->GetAttributeSet<UCombatAttributeSet>() : nullptr;
            }

            bool Start() {
                GRAPH_CHECK(World);
                RegisterParticleAssetTypes(Assets);
                World->SetAssets(&Assets);
                auto* Player = Spawn({0.f, 0.f, 0.f});
                auto* Enemy = Spawn({1.2f, 0.f, 0.f});
                auto* Controller = CoreUObject::Cast<APlayerController>(World->SpawnActor(APlayerController::StaticClass()));
                GRAPH_CHECK(Player && Enemy && Controller && World->BeginPlay());
                GRAPH_CHECK(World->GetFirstPlayerController() == Controller && Controller->Possess(Player));
                ASC = UAbilitySystemComponent::Find(Player);
                Stats = Attributes(Player);
                EnemyStats = Attributes(Enemy);
                GRAPH_CHECK(ASC && Stats && EnemyStats && Player->GetMesh()->GetSkeletalMesh());
                Graph = CoreUObject::Cast<UAnimGraphInstance>(Player->GetMesh()->GetAnimInstance());
                GRAPH_CHECK(Graph && Graph->GetRootNode() && Graph->GetRootNode()->GetNodeType() == "State Machine");
                Machine = static_cast<FAnimNode_StateMachine*>(Graph->GetRootNode());
                for (FGameplayTag Tag : {FGameplayTag(TAG_Event_Attack_Start), FGameplayTag(TAG_Event_Attack_Hit),
                                         FGameplayTag(TAG_Event_Attack_End)}) {
                    ASC->GetGameplayEventDelegate(Tag).Add([this](const FGameplayEventData& Data) {
                        if (Data.EventTag == TAG_Event_Attack_Start) Events += 'S';
                        if (Data.EventTag == TAG_Event_Attack_Hit) Events += 'H';
                        if (Data.EventTag == TAG_Event_Attack_End) Events += 'E';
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
            Test.ASC->HandleAnimNotify("Event.Attack.Hit"); // Deliberate duplicate between Start and End.
            GRAPH_CHECK(Test.Tick(96) && Test.IsMoving() && Test.Events == "SHHE");
            GRAPH_CHECK(!Test.ASC->HasMatchingGameplayTag(TAG_State_Attacking));
            GRAPH_CHECK(Test.EnemyStats->GetHealth() == 80 && Distant->GetHealth() == 100 && Behind->GetHealth() == 100);
            GRAPH_CHECK(Test.ASC->TryActivateAbilityByTag(TAG_Ability_Attack_Melee) == EAbilityActivationResult::OnCooldown);
            std::puts("[GAS] T5 PASS F -> Event.Attack.Start -> Hit -> [injected Hit] -> End, HP front=80 far=100 behind=100, Mana=20 OnCooldown");

            Test.Events.clear();
            GRAPH_CHECK(Test.Tick(64) && Test.Press(Core::EKey::F));
            GRAPH_CHECK(Test.Tick(8) && Test.Events == "S" && Test.Press(Core::EKey::T));
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_State_Stunned) && !Test.ASC->HasMatchingGameplayTag(TAG_State_Attacking));
            GRAPH_CHECK(Test.Tick(120) && Test.Events == "SHE" && Test.IsMoving());
            GRAPH_CHECK(Test.Stats->GetMana() == 10 && Test.EnemyStats->GetHealth() == 80);
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_Cooldown_Attack_Slash));
            std::puts("[GAS] T3 PASS Event.Attack.Start -> T (cancel) -> Hit -> End, damage=0 cost=10 cooldown retained, Movement after clip");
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
            GRAPH_CHECK(Notifies.size() == 3 && Notifies[1].mName == "Event.Attack.Hit");
            Notifies[1].mTime = 1.25;
            GRAPH_CHECK(Sequence->SetNotifies(std::move(Notifies), Error));
            GRAPH_CHECK(Test.Start() && Test.Press(Core::EKey::F) && Test.Tick(8));
            GRAPH_CHECK(Test.Events == "S" && Test.Press(Core::EKey::T) && Test.Tick(64));
            GRAPH_CHECK(!Test.ASC->HasMatchingGameplayTag(TAG_State_Stunned));
            // Production cooldown lasts 3s. Dispel it explicitly to stress an early restart.
            FGameplayTagContainer Cooldown;
            Cooldown.AddTag(TAG_Cooldown_Attack_Slash);
            GRAPH_CHECK(Test.ASC->RemoveActiveEffectsWithGrantedTags(Cooldown) == 1);
            GRAPH_CHECK(Test.Press(Core::EKey::F) && Test.Tick(27));
            GRAPH_CHECK(Test.Events == "SHE" && Test.Machine->GetTargetState() == 5);
            GRAPH_CHECK(Test.ASC->HasMatchingGameplayTag(TAG_State_Attacking) && Test.EnemyStats->GetHealth() == 100);
            GRAPH_CHECK(Test.Tick(160) && Test.Events == "SHESHE" && Test.IsMoving());
            GRAPH_CHECK(!Test.ASC->HasMatchingGameplayTag(TAG_State_Attacking));
            GRAPH_CHECK(Test.EnemyStats->GetHealth() == 80 && Test.Stats->GetMana() == 10);
            std::puts("[GAS] T4 PASS blended A.Hit/A.End while B waits: HP=100; B.Start -> Hit -> End: HP=80");
            return true;
        }
    }

    bool RunGASGraphChecks() {
        return CheckSlashAndStun() && CheckLateNotifies();
    }
}
#endif
