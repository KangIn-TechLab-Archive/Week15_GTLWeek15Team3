#pragma once
#include "Engine/HunterVfx.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntimeReflection.h"
#include "Engine/SceneSerializer.h"
#include "Engine/FWorldContext.h"
#include "Engine/UWorld.h"
#include "Engine/ULevel.h"
#include "Engine/UGameInstance.h"
#include "Engine/APlayerController.h"
#include "Engine/APlayerState.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"

namespace Game {
inline int CheckHunter(int FxHz=0) {
    using namespace Engine;
    using K=Core::EKey;
    auto Check=[](bool Ok,const char* Message) {
        if (!Ok) throw std::runtime_error(Message);
    };
    try {
        Engine::ReflectionModules::RegisterEngine();
        Asset::FAssetManager Assets{"GTLWeek15Team3Game/Content"};
        Engine::RegisterParticleAssetTypes(Assets);
        PhysicsRuntime::ReflectionModules::RegisterPhysicsRuntimeTypes();
        static PhysicsRuntime::FPhysicsRuntime Physics;
        Check(Physics.Initialize(),"physics runtime");
        Assets.SetPhysicsRuntime(&Physics);
        UGameInstance Session;
        for (int Scene=-1;Scene<2;++Scene) {
            Core::FString Error;
            auto Ctx=FSceneSerializer::Load(Assets.GetContentRoot()/"Maps/DevLevel.masset",Error,&Assets,EWorldType::PIE);
            Check(bool(Ctx),Error.c_str());
            auto* W=Ctx->GetWorld();
            W->SetPhysicsRuntime(&Physics);
            Check(W->BeginPlay(),"world start");
            auto* PC=W->GetFirstPlayerController();
            auto* P=CoreUObject::Cast<ATestCharacter>(W->GetInputTarget());
            Check(PC && P && P->Stance() && P->Stance()->Ready(),"possessed Hunter");
            auto* State=PC->GetPlayerState();
            auto* S=UAbilitySystemComponent::Find(P);
            Check(State && S==State->GetAbilitySystemComponent(),"PlayerState owns ASC");
            Core::FInput Input;
            Input.SetFocused(true); Input.SetGameInputEnabled(true);
            auto Step=[&](int Frames=1,K Key=K::None,int Edge=0) {
                for(int I=0;I<Frames;++I) {
                    Input.BeginFrame();
                    if (!I && Key!=K::None) {
                        Input.SetKey(Key,Edge>=0);
                        if (!Edge) Input.SetKey(Key,false);
                    }
                    W->Input(Input,1.f/60);
                    W->Tick(Core::FTime::FromBase(1.f/60));
                }
            };
            auto Expect=[&](const char* Text) {
                if(P->Stance()->Status().find(Text)==std::string::npos)
                    throw std::runtime_error(std::string("Expected ")+Text+" got "+P->Stance()->Status());
            };
            static DEFINE_GAMEPLAY_TAG(Wire,"Cooldown.Hunter.Yado.Wire");
            static DEFINE_GAMEPLAY_TAG(WireSkill,"Ability.Hunter.Yado.Wire");
            static DEFINE_GAMEPLAY_TAG(ChargeSkill,"Ability.Hunter.Graji.Charge");
            FGameplayTagContainer Cooldowns; Cooldowns.AddTag(Wire);
            auto Remaining=[&]() { return S->GetCooldownTimeRemaining(Cooldowns); };
            if(Scene==1) {
                Check(Session.RestorePlayerState(*State),"restore");
                Step(); Expect("Graji"); Expect("charge=0");
                Step(1,K::B); Expect("QS=1"); Expect("Spirit=42 Yellow");
                Check(Remaining()>10 && Remaining()<=12,"travel cooldown");
                Step(1,K::Y); Expect("| 0 ");
                Step(1,K::J); Expect("101");
                W->EndPlay(); break;
            }
            Step(1,K::O); Step(1,K::J); Expect("101");
            Step(1,K::B); Expect("Graji");
            auto Start=P->GetActorLocation();
            auto Goal=Start+FVector{0,3,0};
            P->Stance()->Point(Goal,false); Step(90,K::MouseRight);
            auto Delta=P->GetActorLocation()-Goal;

            Check(std::hypot(Delta.x,Delta.y)<.5,"ground click arrival");
            AActor* Enemy=nullptr;
            for(auto* L:W->GetActiveLevels()) for(auto& Obj:L->GetActors())
                if(CoreUObject::Cast<AEnemyCharacter>(Obj.get())) Enemy=Obj.get();
            Check(Enemy!=nullptr,"DevLevel enemy");
            // Keep the test target from randomly dashing or pushing the player.
            Enemy->GetPrimaryActorTick().SetTickEnabled(false);
            auto Place=[&](float Distance) {
                auto T=P->GetActorTransform();
                T.mLocation=Enemy->GetActorLocation()-T.mRotation.ForwardVector()*Distance;
                P->SetActorTransform(T);
            };
            if (FxHz) {
                // Two transient targets in this throwaway world, never saved to the map.
                auto* Second=W->SpawnActor(Enemy->GetClass());
                auto Fx=P->Stance()->Effects();
                Check(Second && Fx,"multi-target setup");
                auto Health=[](AActor* Actor) {
                    auto ASC=UAbilitySystemComponent::Find(Actor);
                    auto Stats=ASC?static_cast<UCharacterBaseAttributeSet*>(ASC->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute())):nullptr;
                    return Stats?Stats->GetHealth():0.f;
                };
                const float A=Health(Enemy), B=Health(Second);
                Check(A>0 && B>0,"two living targets");
                Step(1,K::B);
                const auto Before=Fx->Impacts;
                for(int I=0;I<2*FxHz;++I) {
                    Input.BeginFrame();
                    if(!I) { Input.SetKey(K::J,true); Input.SetKey(K::J,false); }
                    W->Input(Input,1.f/FxHz);
                    if(I*60/FxHz>=48 && I*60/FxHz<69) {
                        FVector Base,Tip;
                        P->Hunter.Blade(Base,Tip);
                        for(auto Target:{Enemy,Second}) {
                            auto T=Target->GetActorTransform();
                            // Separate the targets along the swing so their capsules
                            // never occlude one another in the obstacle sweep.
                            bool First=I*60/FxHz<58;
                            T.mLocation=(First==(Target==Enemy))
                                ? Base+(Tip-Base)*.85f : Base+FVector{6,0,0};
                            Target->SetActorTransform(T);
                        }
                    }
                    W->Tick(Core::FTime::FromBase(1.f/FxHz));
                }
                std::cout<<"loss="<<A-Health(Enemy)<<","<<B-Health(Second)<<" impacts="<<Fx->Impacts-Before<<"\n";
                Check(Health(Enemy)<A && Health(Second)<B && Fx->Impacts==Before+2,"two distinct impacts");
                W->EndPlay();
                std::cout<<"PASS two targets, two impacts at "<<FxHz<<" Hz\n";
                return 0;
            }
            if (Scene<0) {
                // Isolate counter damage from the other skills' damage to this target.
                Step(1,K::B);
                auto Draw=[&]() {
                    Step(73,K::J); Step(79,K::L); Expect("| 152 ");
                    Step(1,K::MouseX1); Expect("| 155 ");
                };
                static DEFINE_GAMEPLAY_TAG(OpenTag,"State.Yado.ParryOpen");
                static DEFINE_GAMEPLAY_TAG(Boost,"State.Yado.CounterEmpowered");
                auto Defense=[&](bool Open,bool Strong) {
                    Check(S->HasMatchingGameplayTag(OpenTag)==Open &&
                        S->HasMatchingGameplayTag(Boost)==Strong,"defense tags");
                };
                Place(6.f); Draw(); Defense(true,false);
                Check(P->Stance()->View().ParryOpen,"UI window");
                Check(P->Stance()->TryDefend()&&!P->Stance()->TryDefend(),"iai single parry");
                auto* TargetASC=UAbilitySystemComponent::Find(Enemy);
                auto* Health=TargetASC?static_cast<UCharacterBaseAttributeSet*>(TargetASC->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute())):nullptr;
                Check(Health && Health->GetHealth()>0,"live counter target");
                const float Before=Health->GetHealth();
                auto Fx=P->Stance()->Effects();
                const auto Initial=Fx?Fx->Impacts:0;
                Defense(false,true);
                Check(P->Stance()->View().CounterEmpowered && !P->Stance()->View().ParryOpen,"UI parry");
                Step(16); Place(1.25f);
                for(int I=0; I<26 && !P->Stance()->View().Landed; ++I) Step();
                Expect("155 COUNTER / HIT");
                float Last=Health->GetHealth();
                int Hits=0;
                for(int Frame=1; Frame<=35; ++Frame) {
                    Step();
                    if(Health->GetHealth()<Last) {
                        Check(Frame==12 || Frame==20 || Frame==27,"aftercut timing");
                        ++Hits;
                        Last=Health->GetHealth();
                    }
                }
                Check(Hits==3,"three delayed cuts");
                Check(!Fx || Fx->Impacts==Initial+4,"one impact per confirmed strike");
                Check(Health->GetHealth()<Before,"counter damage");
                Defense(false,true);
                Step(1,K::B); Defense(false,false); Step(1,K::B); Draw(); Step(18);
                Defense(false,false);
                Check(!P->Stance()->TryDefend(),"late iai");
                Step(1,K::B); Step(1,K::B); Draw();
                Step(1,K::B); Defense(false,false); Step(1,K::B);
                Draw(); Check(P->Stance()->TryDefend(),"parry without contact");
                const float MissHealth=Health->GetHealth();
                for(int I=0;I<80;++I) { Place(7.f); Step(); }
                Check(!P->Stance()->View().Landed && Health->GetHealth()==MissHealth,"miss has no cuts");
                Step(1,K::B); Step(1,K::B);
                for (int Gauge:{0,30}) {
                    Step(73,K::J);
                    S->GetAttributeSet<UHunterAttributeSet>()->SetSpirit(float(Gauge));
                    Step(1,K::U); Expect("| 147 ");
                    Defense(Gauge>0,false);
                    Check(P->Stance()->TryDefend()==(Gauge>0),"foresight gauge");
                    Step(160); Defense(false,false);
                }
                Step(1,K::I); Check(P->Stance()->TryDefend(),"evade");
                Defense(false,false); Step(21); Check(!P->Stance()->TryDefend(),"late evade");
                W->EndPlay(); continue;
            }
            Place(2.f);
            P->Stance()->Point(Enemy->GetActorLocation(),false);
            Step(1,K::MouseRight); Expect("walking=true"); Expect("charge=0");
            Step(100); Expect("clip=0");
            Place(1.4f);
            P->Stance()->Point(Enemy->GetActorLocation(),false);
            Step(1,K::Q,1); Expect("walking=false"); Expect("clip=101");
            bool Contact=false;
            for(int I=0;I<420&&!Contact;++I) {
                if(I%24==0) Place(1.35f);
                Step(); Contact=P->Stance()->Status().find("hit=true")!=std::string::npos;
            }
            Check(Contact,"manual basic contact");
            Step(105,K::Q,-1);
            Step(1,K::E,1); Expect("clip=111");
            bool SpinHit=false;
            for (int I=0;I<600&&!SpinHit;++I) {
                if (I%12==0) Place(1.05f + .25f * ((I/12)%5));
                P->Stance()->Point(Enemy->GetActorLocation(),false);
                Step();
                SpinHit=P->Stance()->Status().find("hit=true")!=std::string::npos;
            }
            Check(SpinHit,"whirlwind contact");
            Step(1,K::E,-1);
            Step(1,K::B);
            S->GetAttributeSet<UHunterAttributeSet>()->SetSpiritLevel(2);
            Step(8,K::Y);
            Check(Remaining()>11 && S->HasMatchingGameplayTag(WireSkill),"wire activation");
            // Place the test player in kick range independent of the enemy AI's random dash.
            auto Kick=P->GetActorTransform();
            Kick.mLocation=Enemy->GetActorLocation()-Kick.mRotation.ForwardVector()*.95f;
            P->SetActorTransform(Kick);
            Step(15); Expect("| 128 ");
            Step(4,K::K); Expect("| 136 "); Expect("White");
            Step(108); Expect("| 138 ");
            Check(Remaining()<10 && S->HasMatchingGameplayTag(WireSkill),"single wire commit");
            Step(1,K::B);
            Check(!S->HasMatchingGameplayTag(WireSkill)&&Remaining()>0,"swap preserves cooldown");
            auto Reset=[&](){ Step(1,K::B); Expect("Yado"); Step(1,K::B); Expect("Graji"); };
            Reset();
            Step(3,K::K); Expect("clip=0");
            auto Walk=[&]() {
                P->Stance()->Point(P->GetActorLocation()+FVector{0,5,0},false);
                Step(1,K::MouseRight);
            };
            for(auto Key:{K::MouseLeft,K::MouseX1,K::MouseX2,K::I,K::J,K::H}) {
                Step(2,Key); Expect("clip=0");
            }
            Step(45);
            auto Idle=P->GetActorLocation();
            for(auto Key:{K::A,K::S,K::D}) { Step(15,Key,1); Step(1,Key,-1); }
            Step(20,K::W,1); Expect("charge=1");
            auto Drift=P->GetActorLocation()-Idle;
            Check(std::hypot(Drift.x,Drift.y)<.12,"hammer WASD disabled");
            Reset(); Step(1,K::W,-1);
            Step(20,K::Q,1); Step(60,K::W,1); Expect("charge=1");
            Step(1,K::Q,-1); Step(50); Step(1,K::W,-1); Expect("clip=108");
            Reset(); Step(20,K::Q); Step(5,K::W,1); Step(65,K::W,-1);
            Expect("clip=0"); Expect("charge=0"); Reset();
            for(int Stage=1;Stage<=3;++Stage) {
                Step(Stage==1?10:Stage==2?53:103,K::W,1);
                Step(1,K::W,-1);
                Expect(Stage==1?"clip=106":Stage==2?"clip=108":"clip=109");
                Reset();
            }
            Step(100,K::W,1); Walk(); Step(2);
            Step(1,K::W,-1); Expect("clip=110");
            Step(); Step(76); Expect("clip=111");
            Step(1,K::Q); Expect("clip=114");
            Reset(); Step(5,K::W,1); Step(1,K::Space); Step(1,K::W,-1);
            Expect("clip=10"); Reset();
            Step(4,K::W,1); Input.SetFocused(false); Step();
            Input.SetFocused(true); Step(2); Expect("charge=0"); Expect("clip=0");
            Step(2,K::W,1); Reset(); Step(1,K::W,-1); Expect("clip=0");
            Step(4,K::W,1); Step(28,K::W,-1);
            Step(36,K::Q); Expect("clip=107"); Reset();
            for(int Branch:{0,1,2}) {
                Step(100,K::W,1); Walk();
                Step(1,K::W,-1); Step();
                Step(Branch==0?53:Branch==1?125:145);
                if (Branch!=2) Step(1,K::Q);
                Expect(Branch==0?"clip=113":Branch==1?"clip=115":"clip=112");
                Reset();
            }
            auto Open=P->GetActorTransform();
            Open.mLocation=Start;
            P->SetActorTransform(Open);
            auto Pivot=P->GetActorLocation();
            P->Stance()->Point(Pivot+FVector{0,5,0},false);
            Step(125,K::E,1); Expect("clip=111");
            Check(P->GetActorLocation().y>Pivot.y+1,"whirlwind forward");
            Pivot=P->GetActorLocation();
            P->Stance()->Point(Pivot+FVector{0,-5,0},false);
            Step(100); Expect("clip=111");
            Check(P->GetActorTransform().mRotation.ForwardVector().y<-.9f,"whirlwind steering");
            Step(25,K::E,-1); Expect("clip=112"); Reset();
            Step(80,K::E,1); Step(6,K::Q); Expect("clip=115");
            Reset(); Step(30); Expect("clip=0"); Step(1,K::E,-1);
            Step(8,K::E,1); Step(1,K::Space); Step(90); Expect("clip=0");
            Step(1,K::E,-1);
            // Exercise the same buildup path on the player ASC, without modifying enemies.
            static DEFINE_GAMEPLAY_TAG(Eligible,"Combat.Hammer.Stunnable");
            static DEFINE_GAMEPLAY_TAG(Stacks,"State.Hunter.Hammer.Buildup");
            auto Head=[&](){ HunterEffects::AddHeadStrike(*S,*S); };
            Head(); Check(!S->GetTagCount(Stacks),"immune");
            S->AddLooseGameplayTag(Eligible);
            Head(); Step(730); Check(!S->GetTagCount(Stacks),"expiry");
            Step(8,K::E,1); Head(); Head();
            Check(S->GetTagCount(Stacks)==2,"two stacks");
            Head(); Step(); Expect("clip=0");
            Check(!S->GetTagCount(Stacks)&&S->HasMatchingGameplayTag(TAG_Character_State_Stunned),"stun");
            Head(); Step(160); Expect("clip=0");
            Check(!S->GetTagCount(Stacks)&&!S->HasMatchingGameplayTag(TAG_Character_State_Stunned),"recovery");
            Step(1,K::E,-1); Step(8,K::E,1); Expect("clip=111");
            Input.SetFocused(false); Step(); Input.SetFocused(true); Step(); Expect("clip=0");
            S->RemoveLooseGameplayTag(Eligible);
            Reset();
            Step(72,K::Q); Expect("clip=101"); Step(2); Expect("clip=0");
            Step(1,K::Q); Expect("clip=102");
            Step(77,K::Q); Expect("clip=103");
            Reset();
            Step(1,K::Q); Expect("clip=101");
            Step(1,K::Q); Step(1,K::Q);
            Step(69); Expect("clip=101"); Step(2); Expect("clip=102");
            Step(76); Expect("clip=103");
            Step(120); Expect("clip=0");
            Step(1,K::Q,1); Expect("clip=101");
            Step(73); Expect("clip=102");
            Step(76); Expect("clip=103");
            Step(68); Expect("clip=101");
            Step(1,K::MouseRight); Expect("clip=0");
            Step(90); Expect("clip=0");
            Step(1,K::Q,-1);
            Step(1,K::B);
            Step(72,K::J); Step(41,K::J); Expect("| 101 ");
            Step(2); Expect("| 102 ");
            Step(1,K::B); Step(1,K::B);
            Step(60); Check(Remaining()==0,"cooldown expiry");
            auto* Meter=S->GetAttributeSet<UHunterAttributeSet>();
            Meter->SetSpirit(0);
            static DEFINE_GAMEPLAY_TAG(Regen,"State.Yado.SpiritRegen");
            S->ApplyGameplayEffectSpecToSelf(S->MakeOutgoingSpec(GE_YadoSpiritRegen::StaticClass()));
            Check(S->HasMatchingGameplayTag(Regen),"regen active");
            Step(610);
            Check(!S->HasMatchingGameplayTag(Regen) && std::abs(Meter->GetSpirit()-50.f)<.01f,"regen total");
            Step(1,K::Y); Check(Remaining()>11,"wire reactivation");
            Step(1,K::B);
            auto* Attr=S->GetAttributeSet<UHunterAttributeSet>();
            Attr->SetSpirit(42); Attr->SetSpiritLevel(2); Attr->Loadout.ColorTime=33;
            Step(3,K::W,1);
            Check(S->HasMatchingGameplayTag(ChargeSkill),"charge ability");
            auto* Next=CoreUObject::Cast<ATestCharacter>(W->SpawnActor(ATestCharacter::StaticClass()));
            Check(Next && PC->Possess(Next) && UAbilitySystemComponent::Find(Next)==S,"repossess");
            P=Next; Step(1,K::W,-1); Expect("Graji"); Expect("charge=0");
            Check(!S->HasMatchingGameplayTag(ChargeSkill),"possession cancels charge");
            Check(Session.CapturePlayerState(*State),"capture");
            W->EndPlay();
        }
        std::cout<<"PASS DevLevel click movement, manual combo/contact, swap, charge/cancel, possession and travel\n";
        return 0;
    } catch(const std::exception& E) { std::cerr<<E.what()<<'\n'; return 1; }
}
}
