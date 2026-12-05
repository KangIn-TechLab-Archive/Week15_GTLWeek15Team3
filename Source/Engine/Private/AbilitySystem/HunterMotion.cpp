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
    DEFINE_LOG_CATEGORY_STATIC(LogHunter, Log, All);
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

    bool Targetable(AActor& Actor) {
        if (!Actor.IsVisible() || Actor.IsPendingDestroy() || !Alive(Actor)) return false;
        auto* ASC = UAbilitySystemComponent::Find(&Actor);
        return !ASC->HasMatchingGameplayTag(TAG_Character_State_Dead) &&
            (CoreUObject::Cast<AEnemyCharacter>(&Actor) ||
             ASC->HasMatchingGameplayTag(TAG_Character_Boss) ||
             ASC->HasMatchingGameplayTag(TAG_Character_Monster));
    }

    // Snapshot object references before dispatching damage to external GAS handlers.
    template<class FOnDamage>
    bool StrikeTargets(ATestCharacter& Player, FVector A0, FVector B0, FVector A1, FVector B1,
                       float Damage, Core::TArray<CoreUObject::TObjectRef<AActor>>& Seen, FOnDamage OnDamage) {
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
            auto* Part = BladeContact(Volume, A0,B0,A1,B1,Point);
            if (!Part || Obstructed(Player,*Target,Player.GetActorLocation(),Point,.02f)) continue;
            Seen.push_back(Ref);
            const bool Head=std::string_view(Part)=="head";
            FVector Normal=Point-(Head?Volume.Head:Volume.Body);
            if (!Head) Normal.z-=std::clamp(Normal.z,-Volume.HalfAxis,Volume.HalfAxis);
            if (Normal.LengthSquared()<1.e-8f) {
                Normal=Player.GetActorLocation()-Point;
                MACAW_LOG(LogHunter,Log,"contact normal fallback");
            }
            Normal=Normal.Normalized();
            const FVector Axis=B1-B0;
            auto* ASC = UAbilitySystemComponent::Find(Target);
            auto* Stats = static_cast<UCharacterBaseAttributeSet*>(ASC->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute()));
            bool Applied = false;
            if (Stats && Stats->GetHealth()>0) {
                auto Spec = Source->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                Spec.SetSetByCallerMagnitude(TAG_Data_Damage,Damage);
                Spec.bHasHitLocation = true;
                Spec.HitLocation = Point;
                const float Before=Stats->GetHealth();
                Source->ApplyGameplayEffectSpecToTarget(Spec,ASC,&Applied);
                if (Player.Stance()!=Owner || Owner->LifeSerial()!=Life) return false;
                if (Applied && Ref && Stats->GetHealth()>0 && Stats->GetHealth()<Before)
                    OnDamage(Ref,Point-Target->GetActorLocation(),Normal,Axis,Damage);
            }
            MACAW_LOG(LogHunter,Log,"blade contact part={} damageApplied={}",Part,Applied);
            if (Player.Stance()->HammerEquipped() && std::string_view(Part)=="head") {
                FGameplayEventData Event;
                Event.Instigator = CoreUObject::MakeObjectRef(static_cast<AActor*>(&Player));
                Event.Target = Ref;
                Event.EventMagnitude = Damage;
                // Opt-in only. Boss resistances and AI recovery belong to the target.
                if (Applied && Alive(*Target)) HunterEffects::AddHeadStrike(*Source,*ASC);
                ASC->HandleGameplayEvent(HeadStrike,Event);
            }
            Player.Stance()->Contact(Point,Normal,Axis);
            Hit = true;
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
        if (!Pose.Play(Next,true)) { C.Interrupt(); return; }
        C.ChargePose=Next; C.Age=0;
    }
    Pose.Sample(C.Age,false);
    FVector L,R;
    Pose.Blade(L,R);
    const auto Head=(L+R)*.5f;
    if (C.Visual) C.Visual->ChargeGlow(Head,C.ChargeLevel());
    if (C.ChargeLevel()!=Before) {
        C.Log("charge");
        HunterEffects::Cue(*C.Asc.Get(),"Hunter.Glint",C.Visual?Head:C.Player->GetActorLocation());
    }
}
bool GA_HunterMove::TryDefend(GA_HunterStance& C) {
    if (!C.Ready() || !C.Active || C.Blocked()) return false;
    if (Dodge(C.Move) && C.DefenseWindow.IsValid() && C.Asc->HasMatchingGameplayTag(EvadeOpen)
        && C.Age*60 < EvadeFrames) { C.Log("evade"); return true; }
    if (!C.ParryAvailable() || !C.Asc->RemoveActiveGameplayEffect(C.DefenseWindow)) return false;
    C.DefenseWindow={};
    C.CounterBoost=C.Asc->ApplyGameplayEffectSpecToSelf(C.Asc->MakeOutgoingSpec(GE_YadoCounterEmpowered::StaticClass()));
    if (C.Move==155) C.Upgrade();
    HunterEffects::Cue(*C.Asc.Get(),"Hunter.Counter",C.Player->GetActorLocation());
    C.Log("counter");
    return true;
}
void GA_HunterMove::Sweep(GA_HunterStance& C, float From, float To) {
    const auto Life = C.LifeSerial();
    auto& Pose = C.Player->Hunter;
    FVector A0,B0,A1,B1;
    Pose.Blade(A0,B0);
    auto KickSpan=[&](FVector& A,FVector& B) {
        A=C.Player->GetActorLocation();
        B=A+C.Player->GetActorTransform().mRotation.ForwardVector()*1.2f;
    };
    if (C.Move==128) KickSpan(A0,B0);
    Pose.Sample(To,true);
    Pose.Blade(A1,B1);
    if (C.Move==128) KickSpan(A1,B1);
    auto& S = *C.Asc.Get();
    for (const auto& Key : Pose.Sequence()->GetNotifies()) {
        if (Key.mTime>From && Key.mTime<=To) HunterEffects::Cue(S,Key.mName,A1);
        if (C.Active!=this || C.LifeSerial()!=Life) return;
    }
    const auto* Info = Attack(C.Move);
    if (!Info) return;
    for (int I=0; I<3; ++I) {
        if (C.Active!=this || C.LifeSerial()!=Life) return;
        const auto& Span = Info->Hits[I];
        if (!Span.End || To*60 < Span.Begin || From*60 >= Span.End) continue;
        if (C.Visual && C.Move!=128) {
            C.Visual->Style(C.Move,HunterEffects::Level(S),C.Countered());
            float F=To*60.f, Lo=C.Move==101?53.f:float(Span.Begin), Hi=C.Move==101?63.f:float(Span.End);
            float A=std::clamp(std::min(F-Lo,Hi-F)*.5f,0.f,1.f);
            float Speed=(B1-B0).Length()/std::max(To-From,1.e-6f);
            if (F>=Lo && F<=Hi && Speed>1.f)
                C.Visual->Sample(A1,B1,A*A*(3-2*A)*std::min(1.f,Speed/5.f),SampleAge);
            else C.Visual->Break();
        }
        if (Strike!=I) { Strike=I; Victims.clear(); }
        if (!StrikeTargets(*C.Player,A0,B0,A1,B1,C.Active->Damage(C,Span.Damage),Victims,
            [&](auto Ref,FVector Offset,FVector Normal,FVector Axis,float Damage) {
                if (C.Move==155 && C.Countered())
                    {
                    auto* Echo = C.Echo();
                    if (Echo && (Echo->IsActive() ||
                        S.TryActivateAbility(C.EchoHandle) == EAbilityActivationResult::Success))
                        Echo->AfterCuts.push_back({Ref,Offset,Normal,Axis,Damage*.20f});
                }
            })) continue;
        if (C.Active != this || C.LifeSerial()!=Life) return;
        if (!C.Landed) C.Active->FirstHit(C);
        C.Landed = true;
        C.Log("hit");
    }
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
    const float End = std::min(Limit,C.Age+Dt*C.Rate);
    // Substeps keep high-speed blade arcs and wall sweeps even at low display FPS.
    while (C.Age<End) {
        float Prev = C.Age;
        C.Age = std::min(End,C.Age+1.f/120.f);
        SampleAge=(End-C.Age)/C.Rate;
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
    if (int Next=C.Active->FollowUp(C)) { C.Request(Next); return; }
    auto Pending = C.Buffered;
    C.Active->EndAbility();
    if (auto Next=C.Resolve(Pending)) C.Request(Next);
}

// Bound to the confirmed victim, never to subsequent blade overlaps.
void GA_HunterAfterCuts::Tick(GA_HunterStance& C, float Dt) {
    const auto Life = C.LifeSerial();
    constexpr float Times[]{.20f,.32f,.44f};
    auto Pending = std::move(AfterCuts);
    AfterCuts.clear();
    for (auto& Cut:Pending) {
        Cut.Elapsed+=Dt;
        while (Cut.Next<3 && Cut.Elapsed+Epsilon>=Times[Cut.Next]) {
            auto* Target=Cut.Target.Get();
            if (!Target || Target->GetWorld()!=C.Player->GetWorld() || !Targetable(*Target)) {
                Cut.Next=3; break;
            }
            auto* S=UAbilitySystemComponent::Find(Target);
            auto* Stats=static_cast<UCharacterBaseAttributeSet*>(S->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute()));
            if (!Stats || Stats->GetHealth()<=0) { Cut.Next=3; break; }
            ++Cut.Next;
            auto Spec=C.Asc->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Data_Damage,Cut.Damage);
            Spec.bHasHitLocation=true;
            Spec.HitLocation=Target->GetActorLocation()+Cut.Offset;
            bool Applied=false;
            C.Asc->ApplyGameplayEffectSpecToTarget(Spec,S,&Applied);
            if (!IsActive() || C.LifeSerial()!=Life) return;
            if (Applied) C.Contact(Spec.HitLocation,Cut.Normal,Cut.Axis,Cut.Next);
            if (!IsActive() || C.LifeSerial()!=Life) return;
        }
    }
    for (auto& Cut : Pending)
        if (Cut.Next < 3) AfterCuts.push_back(std::move(Cut));
    if (AfterCuts.empty()) EndAbility();
}
}
