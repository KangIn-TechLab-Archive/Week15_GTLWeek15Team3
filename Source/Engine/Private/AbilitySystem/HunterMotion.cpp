#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Engine/Component/UBoxComponent.h"
#include "Engine/AbilitySystem/GA_HunterStance.h"
#include "Engine/HunterVfx.h"
#include "Engine/Component/USphereComponent.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/ATestCharacter.h"
#include "Engine/APlayerController.h"
#include "Engine/Component/USpringArmComponent.h"
#include "Engine/ULevel.h"
#include "Engine/FSceneView.h"
#include "Core/Math/FRay.h"
#include <Windows.h>
#include "HunterMoveRules.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/HunterSound.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "PhysicsRuntime/FBodyInstance.h"
#include "PhysicsRuntime/FPhysicsScene.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/UWorld.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Core/Log/Log.h"
#include "Core/Math/FRotator.h"
#include "CoreUObject/Reflection/Cast.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <sstream>

namespace Engine {
using namespace HunterRules;
namespace {
    FVector Up(float Height) { return {0, 0, Height}; }
    FVector Lerp(FVector A, FVector B, float T) { return A + (B - A) * T; }

    bool Alive(AActor& Actor) {
        auto* ASC = UAbilitySystemComponent::Find(&Actor);
        return ASC && ASC->IsPlaying() && !ASC->HasMatchingGameplayTag(TAG_State_Dead);
    }

    bool Obstructed(AActor& Source, AActor& Target, FVector Start, FVector End, float Radius) {
        auto* Scene = Source.GetWorld()->GetPhysicsScene();
        if (!Scene || !Scene->IsInitialized() || (End - Start).Length() < .001f) return false;
        PhysicsRuntime::FBodySweepHit Hit{};
        return Scene->SweepSphere(Start, End - Start, Core::FLength::FromBase(Radius), Hit,
            [&](const PhysicsRuntime::FBodyInstance& Body) {
                auto* C = Body.GetOwnerComponent();
                return C && (C->GetOwner() == &Source || C->GetOwner() == &Target);
            });
    }

    struct FHurtVolume {
        FVector Head, Body;
        float HeadRadius, Radius, HalfAxis;
    };

    FHurtVolume HurtVolume(AActor& Actor) {
        const auto P = Actor.GetActorLocation();
        if (auto* Character = CoreUObject::Cast<ACharacter>(&Actor)) {
            auto* Capsule = Character->GetCapsuleComponent();
            const float R = Capsule->GetScaledCapsuleRadius().GetBase();
            const float H = Capsule->GetScaledCapsuleHalfHeight().GetBase();
            FVector Head = P + Up(H - .2f);
            auto* Mesh = Character->GetMesh();
            FTransform Bone;
            if (Mesh && Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex("Head"), Bone)) {
                Head = Bone.mLocation + Up(.08f);
            }
            return {Head, P, .22f, R, H - R};
        }
        const float S = std::abs(Actor.GetActorTransform().mScale.z);
        return {P + Up(1.55f * S), P + Up(.78f * S), .22f*S, .40f*S, .40f*S};
    }

    // Sample the swept blade at <=8 cm spacing in time and along the edge.
    // The small margin accounts for gaps and the thickness of the blade.
    const char* BladeContact(const FHurtVolume& V, FVector A0, FVector B0, FVector A1, FVector B1, FVector& Point) {
        const auto Steps = [](float Length) { return std::clamp(int(std::ceil(Length/.08f)), 1, 128); };
        const int TimeSteps = Steps(std::max((A1-A0).Length(), (B1-B0).Length()));
        const int EdgeSteps = Steps(std::max((B0-A0).Length(), (B1-A1).Length()));
        bool Body = false;
        for (int I = 0; I <= TimeSteps; ++I) {
            auto A = Lerp(A0, A1, float(I)/TimeSteps), B = Lerp(B0, B1, float(I)/TimeSteps);
            for (int J = 0; J <= EdgeSteps; ++J) {
                auto P = Lerp(A, B, float(J)/EdgeSteps);
                if ((P-V.Head).Length() <= V.HeadRadius+.065f) {
                    Point = P;
                    return "head";
                }
                auto D = P - V.Body;
                D.z -= std::clamp(D.z, -V.HalfAxis, V.HalfAxis);
                if (!Body && D.Length() <= V.Radius+.065f) {
                    Point = P;
                    Body = true;
                }
            }
        }
        return Body ? "body" : nullptr;
    }

    // Sample rigid box poses along the swing. Distance to a capsule axis
    // is convex along that segment, so minimize it in box-local space.
    const char* BoxContact(const FHurtVolume& V,const FTransform& From,const UBoxComponent& Box,FVector& Point) {
        const auto To=Box.GetTransform();
        const auto E=Box.GetScaledBoxExtent();
        float Travel=(To.mLocation-From.mLocation).Length();
        for(float X:{-E.x,E.x}) for(float Y:{-E.y,E.y}) for(float Z:{-E.z,E.z}) {
            FVector Corner{X,Y,Z};
            Travel=std::max(Travel,(To.mRotation.RotateVector(Corner)-From.mRotation.RotateVector(Corner)).Length());
        }
        const int Steps=std::clamp(int(std::ceil(Travel/.04f)),1,128);
        bool Body=false;
        for(int i=0;i<=Steps;++i) {
            float T=float(i)/Steps;
            auto Center=Lerp(From.mLocation,To.mLocation,T);
            auto Q=From.mRotation.Slerp(To.mRotation,T);
            auto Closest=[&](FVector P) {
                auto L=Q.UnrotateVector(P-Center);
                return Center+Q.RotateVector({std::clamp(L.x,-E.x,E.x),
                    std::clamp(L.y,-E.y,E.y),std::clamp(L.z,-E.z,E.z)});
            };
            auto Head=Closest(V.Head);
            if ((Head-V.Head).LengthSquared()<=V.HeadRadius*V.HeadRadius) {
                Point=Head;
                return "head";
            }
            if(Body || (V.Body-Center).Length()>E.Length()+V.HalfAxis+V.Radius) continue;
            auto Distance=[&](float Z) {
                auto Axis=V.Body+Up(Z);
                return (Closest(Axis)-Axis).LengthSquared();
            };
            float Lo=-V.HalfAxis,Hi=V.HalfAxis;
            for(int j=0;j<24;++j) {
                float A=(2*Lo+Hi)/3,B=(Lo+2*Hi)/3;
                if(Distance(A)<Distance(B)) Hi=B; else Lo=A;
            }
            if(Distance(Lo)<=V.Radius*V.Radius) {
                Point=Closest(V.Body+Up(Lo));
                Body=true;
            }
        }
        return Body?"body":nullptr;
    }

    bool Targetable(AActor& Actor) {
        if (!Actor.IsVisible() || Actor.IsPendingDestroy() || !Alive(Actor)) return false;
        auto* ASC = UAbilitySystemComponent::Find(&Actor);
        return !ASC->HasMatchingGameplayTag(TAG_Character_State_Dead) &&
            (CoreUObject::Cast<AEnemyCharacter>(&Actor) ||
             ASC->HasMatchingGameplayTag(TAG_Character_Boss) ||
             ASC->HasMatchingGameplayTag(TAG_Character_Monster));
    }

    // Snapshot object references before dispatching damage to external GAS handlers.
    template<class FDeferHit>
    bool StrikeTargets(ATestCharacter& Player, FVector A0, FVector B0, FVector A1, FVector B1,
                       float Damage, Core::TArray<CoreUObject::TObjectRef<AActor>>& Seen, const UBoxComponent* Box, const FTransform& Previous, int& Contacts, FDeferHit Defer) {
        auto* Source = UAbilitySystemComponent::Find(&Player);
        Core::TArray<CoreUObject::TObjectRef<AActor>> Targets;
        for (auto* Level : Player.GetWorld()->GetActiveLevels()) {
            if (!Level) continue;
            for (const auto& Actor : Level->GetActors())
                if (Actor && Actor.get()!=&Player && Targetable(*Actor))
                    Targets.push_back(CoreUObject::MakeObjectRef(Actor.get()));
        }
        bool Hit = false;
        auto* Owner = Player.Stance();
        if (!Owner) return false;
        const auto Life = Owner->LifeSerial();
        for (auto Ref : Targets) {
            if (Player.Stance()!=Owner || Owner->LifeSerial()!=Life) return false;
            auto* Target = Ref.Get();
            if (!Target || !Targetable(*Target) ||
                std::any_of(Seen.begin(),Seen.end(),[Target](auto R){ return R.Get()==Target; })) continue;
            FVector Point;
            const auto Volume=HurtVolume(*Target);
            auto* Part = Box ? BoxContact(Volume,Previous,*Box,Point) : BladeContact(Volume, A0,B0,A1,B1,Point);
            if (!Part || Obstructed(Player,*Target,Player.GetActorLocation(),Point,.02f)) continue;
            Seen.push_back(Ref);
            const bool Head=std::string_view(Part)=="head";
            FVector Normal=Point-(Head?Volume.Head:Volume.Body);
            if (!Head) Normal.z-=std::clamp(Normal.z,-Volume.HalfAxis,Volume.HalfAxis);
            if (Normal.LengthSquared()<1.e-8f) {
                Normal=Player.GetActorLocation()-Point;
            }
            Normal=Normal.Normalized();
            const FVector Axis=B1-B0;
            auto* ASC = UAbilitySystemComponent::Find(Target);
            auto* Stats = static_cast<UCharacterBaseAttributeSet*>(ASC->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute()));
            bool Applied = false, ReducedHealth = false;
            if (Stats && Stats->GetHealth()>0) {
                if (Defer(Ref,Point-Target->GetActorLocation(),Normal,Axis,Damage)) {
                    ++Contacts;
                    continue; // no immediate GE, hit cue or hit reward
                }
                auto Spec = Source->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                Spec.SetSetByCallerMagnitude(TAG_Data_Damage,Damage);
                Spec.bHasHitLocation = true;
                Spec.HitLocation = Point;
                const float Before=Stats->GetHealth();
                Source->ApplyGameplayEffectSpecToTarget(Spec,ASC,&Applied);
                if (Player.Stance()!=Owner || Owner->LifeSerial()!=Life) return false;
                ReducedHealth=Applied && Ref && Stats->GetHealth()<Before;
            }
            if (Player.Stance()->HammerEquipped() && std::string_view(Part)=="head") {
                FGameplayEventData Event;
                Event.Instigator = CoreUObject::MakeObjectRef(static_cast<AActor*>(&Player));
                Event.Target = Ref;
                Event.EventMagnitude = Damage;
                // Opt-in only. Boss resistances and AI recovery belong to the target.
                if (Applied && Alive(*Target)) HunterEffects::AddHeadStrike(*Source,*ASC);
                ASC->HandleGameplayEvent(HeadStrike,Event);
            }
            ++Contacts;
            Player.Stance()->Contact(Point,Normal,Axis,0,Box!=nullptr);
            if (ReducedHealth && Box && Box==Player.Hunter.KickBox())
                Player.Hunter.RememberKickTarget(Ref.Get());
            Hit |= !Box || ReducedHealth;
        }
        return Hit;
    }

    // A single recenter press helps reacquire the opponent after a long draw.
    // Keep Field's fixed view and never turn a blade during an active strike.
}
bool HunterRules::CanTarget(AActor& Actor) { return Targetable(Actor); }
void GA_HunterMove::ChargeTick(GA_HunterStance& C, float Dt) {
    auto& Pose=C.Player->Hunter;
    int Before=C.ChargeLevel();
    static_cast<GA_GrajiCharge*>(C.Active)->Elapsed+=Dt;

    auto V=C.Player->GetCharacterMovement()->GetVelocity();
    bool Walking=std::hypot(V.x,V.y)>.15f;
    C.Age+=Dt;
    bool End=C.Age>=Pose.Length();
    int Next=C.ChargePose;
    if (Walking && Next!=118 && Next!=119) Next=118;
    else if (!Walking && (Next==118 || Next==119)) Next=120;
    else if (End) Next=Walking ? 119 : 117;
    if (Next!=C.ChargePose || End) {
        if (!Pose.BeginAbility(*C.Active,Next,true)) { C.Interrupt(); return; }
        C.ChargePose=Next; C.Age=0;
    }
    Pose.Sample(C.Age,false);
    FVector L,R;
    Pose.Blade(L,R);
    const auto Head=(L+R)*.5f;
    if (C.Visual) C.Visual->ChargeGlow(Head,C.ChargeLevel());
    if (C.ChargeLevel()!=Before) {
        HunterEffects::Cue(*C.Asc.Get(),"Hunter.Glint",C.Visual?Head:C.Player->GetActorLocation());
    }
}
void GA_HunterMove::PlayCounterCue(GA_HunterStance& C) {
    HunterEffects::Cue(*C.Asc.Get(),"Hunter.Counter",C.Player->GetActorLocation());
}
void GA_YadoForesight::PlayCounterCue(GA_HunterStance& C) {
    auto& S=*C.Asc.Get();
    auto Success=S.MakeOutgoingSpec(GE_YadoForesightSuccess::StaticClass());
    Success.bHasHitLocation=true;
    Success.HitLocation=C.Player->GetActorLocation();
    S.ApplyGameplayEffectSpecToSelf(Success);
}
namespace {
    // Upright box covering both body bounds, aligned with the horizontal backstep.
    bool OverlapsBackstep(const FVector& Start, const FVector& End, float Radius,
                          float HalfHeight, const UBoxComponent& Attack) {
        const FVector Delta=End-Start;
        const float Run=std::hypot(Delta.x,Delta.y);
        const FVector Along=Run>0.f ? FVector{Delta.x/Run,Delta.y/Run,0} : FVector{1,0,0};
        const FVector A[]={Along,{-Along.y,Along.x,0},{0,0,1}};
        const float ExtentA[]={Radius+Run*.5f,Radius,HalfHeight+std::abs(Delta.z)*.5f};
        const auto T=Attack.GetTransform();
        const auto E=Attack.GetScaledBoxExtent();
        const FVector B[]={T.mRotation.RotateVector({1,0,0}),T.mRotation.RotateVector({0,1,0}),
                           T.mRotation.RotateVector({0,0,1})};
        const float ExtentB[]={std::abs(E.x),std::abs(E.y),std::abs(E.z)};
        const FVector Offset=T.mLocation-(Start+Delta*.5f);
        // Separating axis test for two oriented boxes (6 faces and 9 edge pairs).
        auto Separated=[&](const FVector& Axis) {
            float Reach=0;
            for(int i=0;i<3;++i)
                Reach+=ExtentA[i]*std::abs(A[i].Dot(Axis))+ExtentB[i]*std::abs(B[i].Dot(Axis));
            return std::abs(Offset.Dot(Axis))>Reach+1.e-5f;
        };
        for(int i=0;i<3;++i) {
            if (Separated(A[i]) || Separated(B[i])) return false;
            for(const auto& Edge:B) if (Separated(A[i].Cross(Edge))) return false;
        }
        return true;
    }
}

bool GA_HunterStance::TryMeleeParry(AActor& Attacker,const Core::FString& ComponentName) {
    // Iai guards only the current body bounds.
    if (Ready() && Active && Move==155) {
        const auto Name=ComponentName.empty()?"WeaponOverlapBox":ComponentName;
        for (const auto& Component:Attacker.GetComponents()) {
            if(Component->GetName()!=Name) continue;
            const auto* Box=CoreUObject::Cast<UBoxComponent>(Component.get());
            if(!Box) break;
            const auto* Body=Player->GetCapsuleComponent();
            const auto P=Body->GetTransform().mLocation;
            const float R=Body->GetScaledCapsuleRadius().GetBase();
            const float H=Body->GetScaledCapsuleHalfHeight().GetBase();
            const bool Here=OverlapsBackstep(P,P,R,H,*Box);
            if (!Here || !ParryAvailable() || Player->IsGrabbed() || Blocked() ||
                Asc->HasMatchingGameplayTag(TAG_Hunter_HitProtected)) return false;
            return Active->TryDefend(*this);
        }
    }
    if (!Ready() || !Active || Move!=147 || !ParryAvailable() || ForesightRadius<=0 ||
        Player->IsGrabbed() || Blocked() || Asc->HasMatchingGameplayTag(TAG_Hunter_HitProtected)) return false;
    const Core::FString Name=ComponentName.empty()?"WeaponOverlapBox":ComponentName;
    for (const auto& Component:Attacker.GetComponents()) {
        if (Component->GetName()!=Name) continue;
        const auto* Box=CoreUObject::Cast<UBoxComponent>(Component.get());
        if (!Box) return false;
        const auto* Body=Player->GetCapsuleComponent();
        const float Radius=std::max(ForesightRadius,Body->GetScaledCapsuleRadius().GetBase());
        const float Height=std::max(ForesightHalfHeight,Body->GetScaledCapsuleHalfHeight().GetBase());
        if (!OverlapsBackstep(ForesightOrigin,Body->GetTransform().mLocation,Radius,Height,*Box))
            return false;
        return Active->TryDefend(*this);
    }
    return false;
}

bool GA_HunterMove::TryDefend(GA_HunterStance& C) {
    if (!C.Ready() || !C.Active || C.Blocked()) return false;
    if (Dodge(C.Move) && C.DefenseWindow.IsValid() && C.Asc->HasMatchingGameplayTag(EvadeOpen)
        && C.Age*60 < EvadeFrames) { return true; }
    if (!C.ParryAvailable() || !C.Asc->RemoveActiveGameplayEffect(C.DefenseWindow)) return false;
    C.DefenseWindow={};
    C.CounterBoost=C.Asc->ApplyGameplayEffectSpecToSelf(C.Asc->MakeOutgoingSpec(GE_YadoCounterEmpowered::StaticClass()));
    if (C.Move==155) C.Asc->ApplyGameplayEffectSpecToSelf(C.Asc->MakeOutgoingSpec(GE_YadoCounterProtection::StaticClass()));
    OnCounter(C);
    PlayCounterCue(C);
    return true;
}
namespace {
    bool IsHitWindow(const Asset::FAnimNotifyEvent& Key) {
        return Key.mName=="Hunter.HitWindow" && Key.mDuration>0;
    }
}

// Hunter samples poses directly; drive the same state as the animation graph.
namespace {
    class FBladeNotify final : public UAnimNotifyState_MeleeHit {
    public:
        explicit FBladeNotify(const Asset::FAnimNotifyEvent& Key) {
            mSourceAbilityTag=Key.mSourceAbilityTag;
            mHitComponentName=Key.mHitComponentName;
        }
    };
}

// Keep imported clips untouched. Author the hammer states from the same
// frame table as damage, retaining the clip's swing and other cue keys.
void GA_HunterMove::PrepareHammerWindows(int Motion,const Asset::UAnimSequence& Sequence) {
    HammerKeys=Sequence.GetNotifies();
    std::erase_if(HammerKeys,[](const auto& K){ return K.mName=="Hunter.HitWindow"; });
    for (const auto& Span : Attack(Motion)->Hits) {
        if (!Span.End) continue;
        Asset::FAnimNotifyEvent Key{};
        Key.mTime=Span.Begin/60.;
        Key.mDuration=(Span.End-Span.Begin)/60.;
        Key.mName="Hunter.HitWindow";
        Key.mStateClass="UAnimNotifyState_MeleeHit";
        Key.mSourceAbilityTag="Ability.Hunter.Graji";
        Key.mHitComponentName="HunterHammerBox";
        HammerKeys.push_back(std::move(Key));
    }
}

void GA_HunterMove::ListenForBlade() {
    for(auto Tag : std::initializer_list<FGameplayTag>{TAG_Character_Event_Attack_HitWindow_Begin,TAG_Character_Event_Attack_HitWindow_Tick,
                    TAG_Character_Event_Attack_HitWindow_End})
        ListenForGameplayEvent(Tag,&GA_HunterMove::OnBladeEvent);
}

void GA_HunterMove::OnBladeEvent(const FGameplayEventData& E) {
    auto* P=CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    if (!P || !P->Stance() || P->Stance()->Active!=this || !BladeTag().IsValid() ||
        !HitBox() || !E.HitWindowId || E.Instigator.Get()!=P ||
        E.HitComponentName!=HitBox()->GetName() || !AbilityTags.HasTagExact(E.SourceAbilityTag) ||
        E.SourceAbilityTag!=BladeTag()) return;
    if (E.EventTag==TAG_Character_Event_Attack_HitWindow_Begin && BladeState && !BladeWindowId) {
        BladeWindowId=E.HitWindowId;
        OpenWindow=PendingWindow;
        ++Windows.Begins;
        const int Move=P->Stance()->Move;
        // 각 타격 구간이 처음 열린 프레임에만 재생. 표적 접촉·피해 확정과 별개인 휘두름 연출
        if (P->Stance()->HammerEquipped()) {
            HunterEffects::HammerWindowCue(*GetAbilitySystemComponent(), Move, HitBox()->GetTransform().mLocation,
                P->Stance()->Whirlwind || bHammerWhirlFromE);
        }
        // 154 has a swing key only for its second cut (29f).
        if ((Move==104 || Move==154) && Windows.Begins==1) {
            const auto& Keys=P->Hunter.Sequence()->GetNotifies();
            if (std::none_of(Keys.begin(),Keys.end(),[Move](const auto& Key) {
                return (Move!=154 || Key.mTime<22.f/60.f) &&
                    (Key.mName=="Hunter.Swing" || Key.mName=="Hunter.SpiritSwing");
            })) HunterEffects::Cue(*GetAbilitySystemComponent(),
                "Hunter.Swing",P->GetActorLocation());
        }
    } else if (E.HitWindowId==BladeWindowId) {
        if (E.EventTag==TAG_Character_Event_Attack_HitWindow_Tick) ++Windows.Ticks;
        if (E.EventTag==TAG_Character_Event_Attack_HitWindow_End) {
            ++Windows.NotifyEnds;
            CloseHitWindow();
        }
    }
}

void GA_HunterMove::CloseHitWindow() {
    auto* P=CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    if (auto State=std::move(BladeState); State && P && P->GetMesh())
        State->NotifyEnd(*P->GetMesh(),"Hunter.HitWindow");
    // Also clean up if cancellation already disconnected GAS listeners.
    BladeWindowId=0;
    if (OpenWindow<0) return;
    ++Windows.Ends;
    OpenWindow=Strike=-1;
    Victims.clear();
}

void GA_HunterMove::Sweep(GA_HunterStance& C, float From, float To) {
    const auto Life = C.LifeSerial();
    auto& Pose = C.Player->Hunter;
    FVector A0,B0,A1,B1;
    // Capture before Sample releases the capsule and clears the kick target.
    const auto Locked=Pose.KickTarget();
    Pose.Blade(A0,B0);
    auto KickSpan=[&](FVector& A,FVector& B) {
        A=C.Player->GetActorLocation();
        B=A+C.Player->GetActorTransform().mRotation.ForwardVector()*1.2f;
    };
    if (C.Move==128) KickSpan(A0,B0);
    const bool Blade=BladeTag().IsValid();
    auto* Box=Blade?HitBox():nullptr;
    const FTransform Previous=Box?Box->GetTransform():FTransform{};
    Pose.Sample(To,true);
    Pose.Blade(A1,B1);
    if (C.Move==128) KickSpan(A1,B1);
    auto& S = *C.Asc.Get();
    // W의 충격은 피해 창 시작 대신 실제 접근 프레임에서 샘플한 무기 메시 아래에 월드 고정
    const float ShockTime = float(HammerGroundShockFrame(C.Move)) / 60.f;
    if (From < ShockTime && To >= ShockTime) {
        FVector HammerHead;
        if (Pose.GetHammerHeadWorldLocation(HammerHead)) {
            HunterEffects::HammerGroundShockCue(S, HammerHead);
        }
    }
    if (C.Move==138 && DelayedHits && !DelayedHits->Confirmed &&
        From<Pose.LandingTime() && To>=Pose.LandingTime() && Locked &&
        Locked.Get()->GetWorld()==C.Player->GetWorld() && Targetable(*Locked.Get())) {
        auto* Cuts=C.Echo();
        if (Cuts && (Cuts->IsActive() || S.TryActivateAbility(C.EchoHandle)==EAbilityActivationResult::Success)) {
            if (C.Active!=this || C.LifeSerial()!=Life || !Locked) return;
            const auto Normal=C.Player->GetActorTransform().mRotation.ForwardVector()*-1.f;
            Cuts->AfterCuts.push_back({Locked,{},Normal,{0,0,-1},DelayedHits,Damage(C,60.f),SampleAge});
            DelayedHits->Confirmed=true;
            ++Windows.Contacts;
        }
    }
    int Index=0;
    bool Closing=false, BladeTick=false;
    for (const auto& Key : HammerKeys.empty()?Pose.Sequence()->GetNotifies():HammerKeys) {
        if (Key.mName=="Hunter.HitWindow") {
            if (!Blade || !IsHitWindow(Key)) continue;
            const int Slot=Index++;
            const float Begin=float(Key.mTime), End=float(Key.mTime+Key.mDuration);
            if (From<Begin || From>=End || Slot>=3) continue;
            // Imported clips may contain legacy windows without an active damage span.
            const auto* Move=Attack(C.Move);
            if (!Move || !Move->Hits[Slot].End) continue;
            if (!Box || Key.mStateClass!="UAnimNotifyState_MeleeHit") continue;
            if (!BladeState) {
                auto State=std::make_shared<FBladeNotify>(Key);
                PendingWindow=Slot;
                BladeState=State;
                State->NotifyBegin(*C.Player->GetMesh(),Key.mName,Key.mDuration);
                if (C.Active!=this || C.LifeSerial()!=Life) return;
            }
            const int Before=Windows.Ticks;
            auto State=BladeState;
            if (State) State->NotifyTick(*C.Player->GetMesh(),Key.mName,To-From);
            if (C.Active!=this || C.LifeSerial()!=Life) return;
            BladeTick=Windows.Ticks>Before;
            Closing=To>=End;
            continue;
        }
        // Authored sound keys go Notify -> Event.Hunter.Sound -> GA_HunterSound -> Cue; plain names stay on the named Cue path.
        if (Key.mTime>From && Key.mTime<=To && !HunterSound::Dispatch(*C.Player->GetMesh(),Key))
            HunterEffects::Cue(S,Key.mName,A1);
        if (C.Active!=this || C.LifeSerial()!=Life) return;
    }
    const auto* Info = Attack(C.Move);
    if (!Info) return;
    for (int I=0; I<3; ++I) {
        if (C.Active!=this || C.LifeSerial()!=Life) return;
        const auto& Span = Info->Hits[I];
        if (!Span.End || (Blade && !BladeTick)) continue;
        if (Blade ? OpenWindow!=I : (To*60 < Span.Begin || From*60 >= Span.End)) continue;
        // W 강타의 공중 잔상 생략. 타격 판정과 명중 이펙트는 기존 경로 사용
        if (C.Visual && C.Move!=128 && !HammerChargeRelease(C.Move)) {
            C.Visual->Style(C.Move,HunterEffects::Level(S),C.Countered());
            float F=To*60.f, Lo=float(Span.Begin), Hi=float(Span.End);
            TrailFrames(C.Move,Lo,Hi);
            float A=std::clamp(std::min(F-Lo,Hi-F)*.5f,0.f,1.f);
            float Speed=(B1-B0).Length()/std::max(To-From,1.e-6f);
            if (F>=Lo && F<=Hi && Speed>1.f)
                C.Visual->Sample(A1,B1,A*A*(3-2*A)*std::min(1.f,Speed/5.f),SampleAge);
            else C.Visual->Break();
        }
        if (Strike!=I) {
            Strike=I;
            if (!DelayedHits) Victims.clear();
        }
        const float Amount=C.Active->Damage(C,Span.Damage);
        auto QueueCut=[&](auto Ref,FVector Offset,FVector Normal,FVector Axis,float Damage) {
                // Victims excludes earlier single hits. The body guard remains
                // independent, so a later parry can empower a new contact.
                if (!DelayedHits && (Windows.Contacts==0 || (C.Move==155 && C.Countered()))) {
                    DelayedHits=HitPattern(C);
                }
                if (!DelayedHits) return false;
                auto* Cuts=C.Echo();
                const bool Queued=Cuts && (Cuts->IsActive() ||
                    S.TryActivateAbility(C.EchoHandle)==EAbilityActivationResult::Success);
                if (Queued) {
                    Cuts->AfterCuts.push_back({Ref,Offset,Normal,Axis,DelayedHits,Damage,SampleAge});
                    if (DelayedHits->Motion==155 && !DelayedHits->Confirmed) {
                        DelayedHits->Confirmed=true;
                        HunterEffects::Cue(S,"Hunter.IaiConfirm",Ref.Get()->GetActorLocation()+Offset);
                    }
                }
                return true;
            };
        if (!StrikeTargets(*C.Player,A0,B0,A1,B1,Amount,Victims,Box,Previous,Windows.Contacts,QueueCut)) continue;
        if (C.Active != this || C.LifeSerial()!=Life) return;
        if (!C.Landed) C.Active->FirstHit(C);
        C.Landed = true;
    }
    if (Closing && C.Active==this && C.LifeSerial()==Life) CloseHitWindow();
}

void GA_YadoDraw::OnCounter(GA_HunterStance& C) { C.Upgrade(); }

std::shared_ptr<FDelayedBladeHits> GA_YadoDraw::HitPattern(const GA_HunterStance& C) const {
    if (C.Move!=155 || !C.Countered()) return {};
    return std::make_shared<FDelayedBladeHits>(FDelayedBladeHits{155,6,1.f,.12f,30.f});
}

void GA_HunterMove::Advance(GA_HunterStance& C, float Dt) {
    auto& Pose = C.Player->Hunter;
    auto* Info = Attack(C.Move);
    const float Limit = Info ? std::min(Pose.Length(),Info->Recover/60.f)
                             : Dodge(C.Move) ? std::min(.90f,Pose.Length()) : Pose.Length();
    // Freeze the last sampled combat pose. Only leftover real time counts,
    // so faster playback does not shorten recovery or repeat hits/notifies.
    if (HoldsEnd(C.Move))
        C.EndHold+=std::max(0.f,Dt-std::max(0.f,Limit-C.Age)/C.Rate);
    const float FrameEnd=C.Age+Dt*C.Rate;
    const float End = std::min(Limit,FrameEnd);
    // Substeps keep high-speed blade arcs and wall sweeps even at low display FPS.
    while (C.Age<End) {
        float Prev = C.Age;
        C.Age = std::min(End,C.Age+1.f/120.f);
        // Split the blade path at authored boundaries, including on a long tick.
        if (BladeTag().IsValid()) {
            for (const auto& Key : HammerKeys.empty()?Pose.Sequence()->GetNotifies():HammerKeys) {
                if (!IsHitWindow(Key)) continue;
                for (float Edge : {float(Key.mTime),float(Key.mTime+Key.mDuration)})
                    if (Prev<Edge && Edge<C.Age) C.Age=Edge;
            }
        }
        if (C.Move==138 && Prev<Pose.LandingTime() && C.Age>Pose.LandingTime())
            C.Age=Pose.LandingTime();
        SampleAge=(FrameEnd-C.Age)/C.Rate;
        Sweep(C,Prev,C.Age);
        if (C.Active != this) return;
    }
    if (C.Buffered!=A::None) {
        C.BufferTime -= Dt;
        if (C.BufferTime < -Epsilon) C.Buffered=A::None;
        else if (auto Next=C.Resolve(C.Buffered)) { C.Request(Next); return; }
    }
    if (C.Age+Epsilon < Limit || (HoldsEnd(C.Move) && C.EndHold+Epsilon<AttackEndHold)) return;
    if (C.Hammer && (C.QueuedSwings || C.RepeatBasic) && C.Move>=1101 && C.Move<=1103) {
        if (C.QueuedSwings) --C.QueuedSwings;
        C.Aim=C.Cursor;
        C.Request(C.NextBasic);
        return;
    }
    if (int Next=C.Active->FollowUp(C)) {
        const bool Draw=Next==152 && C.Buffered==A::Primary;
        C.Request(Next);
        if (Draw && C.Move==152) C.Action(A::Primary,ECombatEdge::Press,C.Aim);
        return;
    }
    auto Pending = C.Buffered;
    C.Active->EndAbility();
    if (auto Next=C.Resolve(Pending)) C.Request(Next);
}

// Bound to the confirmed victim, never to subsequent blade overlaps.
void GA_HunterAfterCuts::Tick(GA_HunterStance& C, float Dt) {
    const auto Life = C.LifeSerial();
    auto Pending = std::move(AfterCuts);
    AfterCuts.clear();
    for (auto& Cut:Pending) {
        Cut.Elapsed+=Dt;
        auto& Pattern=*Cut.Pattern;
        const int Count=Pattern.Count;
        // 155 parry counter: two crossing slash flashes lead into the follow-up hits. Presentation only.
        constexpr float CrossTimes[]{.70f,.82f};
        while (Pattern.Motion==155 && !Cut.Next && Cut.Crosses<2 && Cut.Elapsed+Epsilon>=CrossTimes[Cut.Crosses]) {
            auto* Target=Cut.Target.Get();
            if (!Target || Target->GetWorld()!=C.Player->GetWorld() || !Targetable(*Target)) break;
            HunterEffects::Cue(*C.Asc.Get(),"Hunter.IaiCross",Target->GetActorLocation()+Cut.Offset,{},Cut.Crosses);
            if (!IsActive() || C.LifeSerial()!=Life) return;
            ++Cut.Crosses;
        }
        while (Cut.Next<Count && Cut.Elapsed+Epsilon>=Pattern.Delay+Pattern.Interval*Cut.Next) {
            auto* Target=Cut.Target.Get();
            if (!Target || Target->GetWorld()!=C.Player->GetWorld() || !Targetable(*Target)) {
                Cut.Next=Pattern.Count; break;
            }
            auto* S=UAbilitySystemComponent::Find(Target);
            auto* Stats=static_cast<UCharacterBaseAttributeSet*>(S->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute()));
            if (!Stats || Stats->GetHealth()<=0) { Cut.Next=Pattern.Count; break; }
            ++Cut.Next;
            auto Spec=C.Asc->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Data_Damage,Cut.Damage);
            Spec.bHasHitLocation=true;
            Spec.HitLocation=Pattern.Motion==138 ? HurtVolume(*Target).Body : Target->GetActorLocation()+Cut.Offset;
            bool Applied=false;
            const float Before=Stats->GetHealth();
            C.Asc->ApplyGameplayEffectSpecToTarget(Spec,S,&Applied);
            if (!IsActive() || C.LifeSerial()!=Life) return;
            if (!Applied || !Cut.Target || Stats->GetHealth()>=Before) continue;
            if (!Pattern.Rewarded) {
                Pattern.Rewarded=true;
                if (C.Active && C.Active->DelayedHits==Cut.Pattern) C.Landed=true;
                if (Pattern.SpiritReward>0) C.EarnSpirit(Pattern.SpiritReward);
                if (Pattern.Motion==155) HunterEffects::Cue(*C.Asc.Get(),"Hunter.IaiCut",Spec.HitLocation);
            }
            C.EchoMotion=Pattern.Motion;
            C.Contact(Spec.HitLocation,Cut.Normal,Cut.Axis,Cut.Next,true);
            if (!IsActive() || C.LifeSerial()!=Life) return;
        }
    }
    for (auto& Cut : Pending)
        if (Cut.Next < Cut.Pattern->Count) AfterCuts.push_back(std::move(Cut));
    if (AfterCuts.empty()) EndAbility();
}
}
