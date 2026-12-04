#include "Engine/HunterCombat.h"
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
#include "AbilitySystem/HunterMoveRules.h"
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
        for (auto Ref : Targets) {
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
                if (Applied && Ref && Stats->GetHealth()>0 && Stats->GetHealth()<Before)
                    OnDamage(Ref,Point-Target->GetActorLocation(),Normal,Axis,Damage);
            }
            MACAW_LOG(LogHunter,Log,"blade contact part={} damageApplied={}",Part,Applied);
            if (Player.Combat.HammerEquipped() && std::string_view(Part)=="head") {
                FGameplayEventData Event;
                Event.Instigator = CoreUObject::MakeObjectRef(static_cast<AActor*>(&Player));
                Event.Target = Ref;
                Event.EventMagnitude = Damage;
                // Opt-in only. Boss resistances and AI recovery belong to the target.
                if (Applied && Alive(*Target)) HunterEffects::AddHeadStrike(*Source,*ASC);
                ASC->HandleGameplayEvent(HeadStrike,Event);
            }
            Player.Combat.Contact(Point,Normal,Axis);
            Hit = true;
        }
        return Hit;
    }

    // A single recenter press helps reacquire the opponent after a long draw.
    // Keep Field's fixed view and never turn a blade during an active strike.
    void FaceOpponent(ATestCharacter& P, bool TurnBody) {
        auto* World = P.GetWorld();
        float Distance = 24.f*24.f;
        FVector Direction{};
        for (auto* Level : World->GetActiveLevels()) {
            if (!Level) continue;
            for (const auto& Enemy : Level->GetActors()) {
                if (!Enemy || Enemy->IsPendingDestroy() || !Enemy->IsVisible() ||
                    !Targetable(*Enemy)) continue;
                auto D = Enemy->GetActorLocation()-P.GetActorLocation();
                D.z = 0;
                if (D.LengthSquared() > .001f && D.LengthSquared() < Distance) {
                    Direction = D;
                    Distance = D.LengthSquared();
                }
            }
        }
        if (Direction.LengthSquared() == 0) return;
        float Yaw = std::atan2(Direction.y,Direction.x)*57.2957795f;
        if (auto* Boom = P.GetCameraBoom(); Boom && World->GetActiveCamera() == P.GetFollowCamera()) {
            auto Rotation = Boom->GetControlRotation();
            Rotation.yaw = Yaw;
            Boom->SetControlRotation(Rotation);
            if (auto* Controller = World->GetFirstPlayerController()) Controller->SetControlRotation(Rotation);
        }
        if (TurnBody) {
            auto T = P.GetActorTransform();
            T.mRotation = FQuat{FRotator{0,Yaw,0}};
            P.SetActorTransform(T);
        }
    }
}

bool FHunterCombat::Init(ATestCharacter& Owner) {
    if (Ready()) return true;
    auto* S = UAbilitySystemComponent::Find(&Owner);
    if (!S || !Owner.Hunter.Init(Owner)) return false;
    Player = &Owner;
    Asc = CoreUObject::MakeObjectRef(S);
    if (!S->GetAttributeSet<UHunterAttributeSet>()) {
        if (!S->InitAttributeSet<UHunterAttributeSet>()) return false;
        auto Init = S->MakeOutgoingSpec(GE_CharacterBase_Init::StaticClass());
        Init.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 150.f);
        bool Applied = false;
        S->ApplyGameplayEffectSpecToSelf(Init, &Applied);
        if (!Applied) return false;
    }
    if (!HunterEffects::Init(*S)) return false;
    // GiveAbility reuses the PlayerState spec on repossession.
    for (int EntryMotion : {101,106,147,151,128,1101,Charging,1111,1134,10}) {
        auto* Class=SkillFor(EntryMotion);
        auto Handle=S->GiveAbility(Class);
        if (!Handle.IsValid()) { Skills.clear(); return false; }
        Skills.emplace(Class,Handle);
    }
    if (!S->HasMatchingGameplayTag(TAG_Character_Player)) S->AddLooseGameplayTag(TAG_Character_Player);
    Owner.GetCapsuleComponent()->SetHiddenInGame(true);
    auto Component=CoreUObject::NewObject<UHunterVfx>();
    Component->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
    auto* Fx=Component.get();
    if (Owner.AddComponent(std::move(Component))) {
        if (Fx->Load()) Visual=CoreUObject::MakeObjectRef(Fx);
        else Owner.RemoveComponent(Fx);
    }
    MACAW_LOG(LogHunter,Log,"Hunter masks ready={}",bool(Visual));
    auto Loadout=S->GetAttributeSet<UHunterAttributeSet>()->Loadout;
    Quick=Loadout.Quick;
    ColorTime=Loadout.ColorTime;
    if (Loadout.Hammer) Equip(true);
    Log("equipped");
    return true;
}
bool FHunterCombat::Ready() const { return Player && Asc.Get() && !Skills.empty(); }
bool FHunterCombat::Blocked() const {
    return Reacting || Unfocused || Asc->HasMatchingGameplayTag(TAG_State_Dead) ||
        Asc->HasMatchingGameplayTag(TAG_Character_State_Dead) || Asc->HasMatchingGameplayTag(TAG_Character_State_Stunned);
}
bool FHunterCombat::Locked() const { return Ready() && ((Active && Move!=Charging) || Blocked()); }

void FHunterCombat::Finish(bool Cancelled) {
    if (Visual) Visual->Break();
    PendingClick = {};
    if (Counter(Move)) {
        LastResult = std::format("{} {} / {}{}", Move, Countered() ? "COUNTER" : "FAIL",
            Landed ? "HIT" : "MISS", Move != 155 ? "" : Countered() ? " #63" : " #62");
    }
    Log(Cancelled ? "cancel" : "end");
    if (Cancelled) { Following=RepeatBasic=Whirlwind=false; NextBasic=1101; QueuedSwings=0; }
    Active = nullptr;
    Move = Locomotion = 0;
    Age = 0;
    Victims.clear();
    ClearDefense();
    Landed = false;
    Buffered = A::None;
}
void FHunterCombat::Interrupt() {
    QueuedSwings=0;
    NextBasic=1101;
    Whirlwind=false;
    Following=RepeatBasic=false;
    PendingClick = {};
    if (Active) Active->CancelAbility();
    ClearDefense();
    Buffered = A::None;
}
void FHunterCombat::Stop() {
    ClearRegen();
    if (!Ready()) return;
    Interrupt();
    if (Hammer) {
        Equip(false);
        Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.Hammer=true;
    }
    if (Visual) Player->RemoveComponent(Visual.Get());
    if (Marker) Player->RemoveComponent(Marker.Get());
    if (Asc->GetOwner() == Player) {
        for (const auto& Skill:Skills) Asc->ClearAbility(Skill.second);
        Asc->RemoveLooseGameplayTag(TAG_Character_Player);
    }
    *this = FHunterCombat{};
}

void FHunterCombat::Keyboard(const Core::FInput& Input, FVector Direction) {
    if (!Ready()) return;
    if (Input.LostFocusThisFrame() || !Input.IsFocused() || !Input.IsGameInputEnabled()) {
        Action(A::None, ECombatEdge::Cancel, {});
        Unfocused = true;
        return;
    }
    Unfocused = false;
    ReceivedInput = true;
    constexpr auto Route = Core::EInputRoute::Game;
    auto& Loadout=Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout;
    Quick=Loadout.Quick;
    ColorTime=Loadout.ColorTime;
    if (Hammer!=Loadout.Hammer) Equip(Loadout.Hammer);
    if (Hammer) { Pointer(Input,Direction); return; }
    using Key = Core::EKey;
    auto Press = [&](Key K) { return Input.WasPressed(K,Route); };
    auto Down = [&](Key K) { return Input.IsDown(K,Route) || Press(K); };
    auto Pair = [&](Key X, Key Y) { return Down(X) && Down(Y) && (Press(X) || Press(Y)); };
    A Chord = A::None;
    if (Attack(Move) && Pair(Key::MouseX1,Key::Space)) Chord = A::Special;
    else if (Attack(Move) && Pair(Key::MouseX1,Key::MouseRight)) Chord = A::Counter;
    else if ((!Active || Attack(Move)) && Pair(Key::MouseLeft,Key::MouseRight)) Chord = A::Fade;
    if (Chord != A::None && !Press(Key::B) && !Press(Key::I)) {
        PendingClick = {};
        Action(Chord,ECombatEdge::Press,Direction);
        return;
    }
    // Allow adjacent-frame clicks to form a chord before committing a single.
    // Draw counters are always immediate. Never carry a click across a move.
    float Now = Player->GetWorld()->GetTimeSeconds();
    if (PendingClick.Action != A::None &&
        (!Down(PendingClick.Key) || Now-ClickAt >= .055f)) {
        auto Pending = PendingClick.Action;
        PendingClick = {};
        if (!Press(Key::B) && !Press(Key::I)) Action(Pending,ECombatEdge::Press,ClickDirection);
    }
    bool Consumed = false;
    for (auto Bind : CombatBindings) {
        if (Input.WasPressed(Bind.Key, Route)) {
            if (!Consumed) {
                bool Wait = ((Bind.Key==Key::MouseLeft || Bind.Key==Key::MouseRight) && (!Active || Attack(Move))) ||
                    ((Bind.Key==Key::MouseX1 || Bind.Key==Key::Space) && Attack(Move));
                if (Wait && Input.IsDown(Bind.Key,Route) && !Blocked()) {
                    PendingClick = Bind;
                    ClickAt = Now;
                    ClickDirection = Direction;
                } else Action(Bind.Action,ECombatEdge::Press,Direction);
            }
            if (Bind.Action != A::Inspect && Bind.Action != A::QuickSheath && Bind.Action != A::Face) Consumed = true;
        } else if (Input.IsDown(Bind.Key, Route)) Action(Bind.Action,ECombatEdge::Hold,Direction);
        if (Input.WasReleased(Bind.Key, Route)) Action(Bind.Action,ECombatEdge::Release,Direction);
    }
}
void FHunterCombat::Action(A Button, ECombatEdge Edge, FVector Direction) {
    if (!Ready()) return;
    if (Edge == ECombatEdge::Cancel) { Interrupt(); return; }
    if (Hammer && Move==Charging && Edge==ECombatEdge::Release && Button==A::Weapon && !Blocked()) {
        bool Moving=Direction.LengthSquared()>.01f || Following;
        Aim=Cursor;
        Following=RepeatBasic=false;
        Request(Active->ReleaseCharge(*this,Moving));
        return;
    }
    if (Edge != ECombatEdge::Press) return;
    if (Button == A::Inspect) { Log("inspect"); return; }
    if (Blocked()) return;
    if (Button == A::Face) { FaceOpponent(*Player,!Active || Move==152); Log("face"); return; }
    if (Button == A::QuickSheath) { Quick = (Quick+1)%4; Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.Quick=Quick; Log("quick"); return; }
    Aim = Direction;
    if (Button == A::Equip) { Equip(!Hammer); return; }
    if (Button == A::Evade && !Dodge(Move)) {
        const float Yaw = Player->GetActorTransform().GetRotator().yaw * .0174532925f;
        float X = Aim.x*std::cos(Yaw) + Aim.y*std::sin(Yaw);
        float Y = Aim.y*std::cos(Yaw) - Aim.x*std::sin(Yaw);
        Interrupt();
        Request((Hammer?Bank:0)+(std::abs(X)>=std::abs(Y) ? (X>=0 ? 10:13) : (Y>0 ? 12:11)));
        return;
    }
    Buffered = A::None;
    if (int M = Resolve(Button)) { Request(M); return; }
    if (Hammer && Button==A::Weapon) {
        if (!HoldsEnd(Move)) return;
        // Pointer clears this request on release, before Advance can consume it.
        QueuedSwings=0;
        RepeatBasic=false;
    }
    if ((Attack(Move) || Move==138 || Dodge(Move)) && (Button == A::Primary || Button == A::Secondary ||
        Button == A::Kick || Button == A::Special || Button == A::Weapon || Button == A::Fade)) {
        Buffered = Button;
        BufferTime = HoldsEnd(Move) && Button!=A::Special
            ? Player->Hunter.Length()/Rate + AttackEndHold + BufferSeconds : BufferSeconds;
    }
}

int FHunterCombat::Resolve(A Button) const {
    return GA_HunterMove::Resolve(*this,Button);
}
void FHunterCombat::Request(int M) {
    Buffered = A::None;
    if (HunterEffects::Spirit(*Asc.Get()) + Epsilon < Cost(M)) { Log("low spirit"); return; }
    auto Skill=Skills.find(SkillFor(M));
    if (Skill==Skills.end() || Blocked() || (M==128 && Asc->HasMatchingGameplayTag(WireCooldown))) return;
    if (Active && Active->GetClass()==Skill->first && M!=128) {
        Active->ContinuePhase(M);
        return;
    }
    if (Active) Active->EndAbility();
    Requested = M;
    const auto Result = Asc->TryActivateAbility(Skill->second);
    Requested = 0;
    if (Result != EAbilityActivationResult::Success) Log(ToString(Result));
}

void FHunterCombat::Equip(bool NewHammer) {
    if (NewHammer==Hammer) return;
    Interrupt();
    if (!Player->Hunter.Play(1,NewHammer)) { Log("missing equipment assets"); return; }
    auto* PC=Player->GetWorld()->GetFirstPlayerController();
    auto* Boom=Player->GetCameraBoom();
    if (NewHammer) {
        if (PC) { SavedCursor=PC->ShouldShowMouseCursor(); PC->SetShowMouseCursor(true); }
        if (Boom) {
            auto R=Boom->GetControlRotation();
            SavedPitch=R.pitch; SavedLength=Boom->GetTargetArmLength();
            R.pitch=-53; Boom->SetControlRotation(R); Boom->SetTargetArmLength(10);
        }
        Cursor=Player->GetActorTransform().mRotation.ForwardVector()*1.8f;
        if (!Marker) {
            auto Sphere=CoreUObject::NewObject<USphereComponent>();
            Sphere->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
            Sphere->SetSphereRadius(Core::FLength::FromBase(.23f));
            auto* Raw=Sphere.get();
            if (Player->AddComponent(std::move(Sphere))) Marker=CoreUObject::MakeObjectRef(Raw);
        }
    } else {
        if (PC) PC->SetShowMouseCursor(SavedCursor);
        if (Boom) {
            auto R=Boom->GetControlRotation();
            R.pitch=SavedPitch; Boom->SetControlRotation(R); Boom->SetTargetArmLength(SavedLength);
        }
    }
    if (Visual) Visual->Break(true);
    Hammer=Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.Hammer=NewHammer;
    if (Marker) Marker->SetHiddenInGame(!Hammer);
    Locomotion=0;
    ClearRegen();
    LastResult.clear();
    Log("equip");
}

int FHunterCombat::ChargeLevel() const { return Move==Charging && Active ? static_cast<GA_GrajiCharge*>(Active)->Stage() : 0; }

void FHunterCombat::ChargeTick(float Dt) {
    auto& Pose=Player->Hunter;
    int Before=ChargeLevel();
    static_cast<GA_GrajiCharge*>(Active)->Elapsed+=Dt;

    auto V=Player->GetCharacterMovement()->GetVelocity();
    bool Walking=std::hypot(V.x,V.y)>.15f;
    Age+=Dt;
    bool End=Age>=Pose.Length();
    int Next=ChargePose;
    if (Walking && Next!=118 && Next!=119) Next=118;
    else if (!Walking && (Next==118 || Next==119)) Next=120;
    else if (End) Next=Walking ? 119 : 117;
    if (Next!=ChargePose || End) {
        if (!Pose.Play(Next,true)) { Interrupt(); return; }
        ChargePose=Next; Age=0;
    }
    Pose.Sample(Age,false);
    FVector L,R;
    Pose.Blade(L,R);
    const auto Head=(L+R)*.5f;
    if (Visual) Visual->ChargeGlow(Head,ChargeLevel());
    if (ChargeLevel()!=Before) {
        Log("charge");
        HunterEffects::Cue(*Asc.Get(),"Hunter.Glint",Visual?Head:Player->GetActorLocation());
    }
}
int FHunterCombat::HammerNext(A Button) const {
    return GA_HunterMove::HammerNext(*this,Button);
}
void FHunterCombat::Point(FVector WorldPoint, bool Select) {
    if (!Ready() || !Hammer || Blocked()) return;
    auto Origin=Player->GetActorLocation();
    Cursor=WorldPoint-Origin;
    Cursor.z=0;
    if (Marker) {
        auto T=Marker->GetTransform();
        T.mLocation=Origin+Cursor;
        T.mLocation.z-=Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase()-.15f;
        Marker->SetTransform(T);
        Marker->SetShapeColor(FVector4{.05f,.82f,1,1});
    }
    if (!Select) return;
    RepeatBasic=false;
    QueuedSwings=0;
    Buffered=A::None;
    if (Active && Move!=Charging && !Dodge(Move)) Interrupt();
    Following=true; Destination=WorldPoint; Repath=0;
    Log("walk");
}

void FHunterCombat::Follow(FVector Manual) {
    if (Manual.LengthSquared()>.01f) Following=false;
    if (!Following || Blocked()) return;
    auto Start=Player->GetActorLocation();
    auto D=Destination-Start; D.z=0;
    if (D.Length()<.18f) { Following=false; return; }
    if (Locked()) return;
    auto* W=Player->GetWorld();
    if (W->GetTimeSeconds()>=Repath) {
        Waypoint=Destination;
        if (auto* Nav=W->GetSubsystem<UNavigationSystem>(); Nav && Nav->GetDefaultNavData()) {
            const auto Path=Nav->FindPath(Start,Destination);
            for (auto Node:Path.mPoints) {
                if (std::hypot(Node.x-Start.x,Node.y-Start.y)>.25f) { Waypoint=Node; break; }
            }
        }
        Repath=W->GetTimeSeconds()+.15f;
    }
    D=Waypoint-Start; D.z=0;
    if (D.Length()>.08f) Player->AddMovementInput(D.Normalized(),1.f);
}

void FHunterCombat::Pointer(const Core::FInput& Input,FVector Direction) {
    using K=Core::EKey;
    constexpr auto Route=Core::EInputRoute::Game;
    auto Press=[&](K Key){ return Input.WasPressed(Key,Route); };
    if (Press(K::P)) Log("inspect");
    if (Blocked()) return;
    if (Press(K::B)) { Action(A::Equip,ECombatEdge::Press,{}); return; }
    if (Press(K::Space) || Press(K::I)) { Action(A::Evade,ECombatEdge::Press,Direction); return; }
    auto* Camera=Player->GetWorld()->GetActiveCamera();
    float Angle=(Camera?Camera->GetTransform().GetRotator().yaw:0)*.0174532925f;
    FVector Forward{std::cos(Angle),std::sin(Angle),0}, Right{-Forward.y,Forward.x,0};
    auto Delta=Input.GetMouseDelta(Route);
    Cursor+=Right*(Delta.x*.014f)-Forward*(Delta.y*.018f);
    if (Cursor.Length()>7) Cursor=Cursor.Normalized()*7;
    // Standalone coordinates are client pixels. Embedded PIE captures relative
    // motion instead; there the ground marker is the authoritative cursor.
    RECT Client{};
    FSceneView View;
    FRay Ray;
    if (Camera && Player->GetWorld()->GetWorldType()==EWorldType::Game &&
        GetClientRect(GetActiveWindow(),&Client) &&
        Camera->GetCameraView({float(Client.right),float(Client.bottom)},View) &&
        View.Deproject(Input.GetMousePosition(Route),Ray) && Ray.mDirection.z<-.04f) {
        auto Origin=Player->GetActorLocation();
        float Z=Origin.z-Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
        auto Pos=Ray.mOrigin+Ray.mDirection*((Z-Ray.mOrigin.z)/Ray.mDirection.z);
        Cursor=Pos-Origin; Cursor.z=0;
    }
    if (Buffered==A::Weapon && (!Input.IsDown(K::MouseX1,Route) || Input.WasReleased(K::MouseX1,Route)))
        Buffered=A::None;
    const bool Walk=Press(K::MouseRight);
    Point(Player->GetActorLocation()+Cursor,Walk);
    if (Walk) {
        if (Move==Charging && Input.WasReleased(K::MouseX1,Route)) Interrupt();
        Following=true;
        Follow({});
        return;
    }
    if (!Input.IsDown(K::MouseLeft,Route)) RepeatBasic=false;
    // A fresh edge starts a channel. The original key owns its release.
    if (!Active && (Press(K::MouseX2) || Press(K::Q))) {
        Following=RepeatBasic=false;
        SpinKey=Press(K::MouseX2)?K::MouseX2:K::Q;
        Aim=Direction.LengthSquared()>.01f ? Direction : Cursor;
        Turns=0;
        Request(1111);
        Whirlwind=Move==1111;
        return;
    }
    if (Whirlwind) {
        if (!Input.IsDown(SpinKey,Route) || Input.WasReleased(SpinKey,Route)) SpinKey=K::None;
        Aim=Direction.LengthSquared()>.01f ? Direction : Cursor;
        if (Press(K::MouseLeft) || Press(K::J)) Action(A::Primary,ECombatEdge::Press,Aim);
        return;
    }
    if (Press(K::MouseX1)) Action(A::Weapon,ECombatEdge::Press,Cursor);
    if (Input.WasReleased(K::MouseX1,Route)) {
        if (Buffered==A::Weapon) Buffered=A::None;
        Action(A::Weapon,ECombatEdge::Release,Direction);
    }
    if (!Active && NextBasic==1101 && Press(K::J) && Direction.LengthSquared()>.01f) {
        Following=RepeatBasic=false;
        Aim=Direction;
        Request(1104);
    } else if (Press(K::J) || Press(K::MouseLeft)) {
        Following=false;
        RepeatBasic=Press(K::MouseLeft) && (!Active || (Move>=1101 && Move<=1103));
        if (RepeatBasic && Active) QueuedSwings=std::min(2,QueuedSwings+1);
        else Action(A::Primary,ECombatEdge::Press,Cursor);
    }
    if ((QueuedSwings || RepeatBasic) && Buffered==A::None && HammerNext(A::Primary)) {
        if (QueuedSwings) --QueuedSwings;
        Action(A::Primary,ECombatEdge::Press,Cursor);
    }
    if (Press(K::H)) {
        RepeatBasic=Following=false;
        Action(A::Secondary,ECombatEdge::Press,Cursor);
    }
    Follow(Direction);
}

void FHunterCombat::Upgrade() {
    HunterEffects::Change(*Asc.Get(),0,1);
    ColorTime = Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime = LevelSeconds;
}
bool FHunterCombat::Countered() const {
    return CounterBoost.IsValid() && Asc && Asc->HasMatchingGameplayTag(Empowered);
}
bool FHunterCombat::ParryAvailable() const {
    // Guard the exact motion boundary even if the ASC expires effects later this tick.
    return Counter(Move) && DefenseWindow.IsValid() && Asc->HasMatchingGameplayTag(ParryOpen)
        && Age*60 < (Move==147 ? ForesightFrames : IaiFrames);
}
void FHunterCombat::ClearDefense() {
    if (Asc && DefenseWindow.IsValid()) Asc->RemoveActiveGameplayEffect(DefenseWindow);
    if (Asc && CounterBoost.IsValid()) Asc->RemoveActiveGameplayEffect(CounterBoost);
    DefenseWindow={};
    CounterBoost={};
}
bool FHunterCombat::TryDefend() {
    if (!Ready() || !Active || Blocked()) return false;
    if (Dodge(Move) && DefenseWindow.IsValid() && Asc->HasMatchingGameplayTag(EvadeOpen)
        && Age*60 < EvadeFrames) { Log("evade"); return true; }
    if (!ParryAvailable() || !Asc->RemoveActiveGameplayEffect(DefenseWindow)) return false;
    DefenseWindow={};
    CounterBoost=Asc->ApplyGameplayEffectSpecToSelf(Asc->MakeOutgoingSpec(GE_YadoCounterEmpowered::StaticClass()));
    if (Move==155) Upgrade();
    HunterEffects::Cue(*Asc.Get(),"Hunter.Counter",Player->GetActorLocation());
    Log("counter");
    return true;
}
void FHunterCombat::React() {
    if (!Ready()) return;
    Interrupt();
    Reacting = true;
    Age = 0;
    Locomotion = 0;
    if (Asc->HasMatchingGameplayTag(TAG_State_Dead)) {
        ClearRegen();
        ColorTime = Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime = 0;
        HunterEffects::Change(*Asc.Get(), -100, -3);
    }
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->Hunter.Play(-1,Hammer);
    Log("hurt");
}
UHunterVfx* FHunterCombat::Effects() const { return Visual.Get(); }
bool FHunterCombat::RenderCue(int Kind,FVector Position) {
    if (!Visual) return false;
    if (Kind==0 && !EchoContact && (Hammer || Move==128)) Kind=1;
    Visual->Style(EchoContact?155:Move,HunterEffects::Level(*Asc.Get()),Countered(),EchoContact);
    if (Kind==2) {
        FVector Grip,Tip;
        Player->Hunter.Blade(Grip,Tip);
        Position=Grip;
    }
    Visual->Burst(Kind,Position,ContactNormal,ContactAxis);
    Visual->Publish();
    return true;
}
void FHunterCombat::Contact(FVector Point,FVector Normal,FVector Direction,int Echo) {
    ContactNormal=Normal;
    ContactAxis=Direction;
    EchoContact=Echo;
    HunterEffects::Cue(*Asc.Get(),"Hunter.Contact",Point);
    EchoContact=0;
}

void FHunterCombat::Sweep(float From, float To) {
    auto& Pose = Player->Hunter;
    FVector A0,B0,A1,B1;
    Pose.Blade(A0,B0);
    auto KickSpan=[&](FVector& A,FVector& B) {
        A=Player->GetActorLocation();
        B=A+Player->GetActorTransform().mRotation.ForwardVector()*1.2f;
    };
    if (Move==128) KickSpan(A0,B0);
    Pose.Sample(To,true);
    Pose.Blade(A1,B1);
    if (Move==128) KickSpan(A1,B1);
    auto& S = *Asc.Get();
    for (const auto& Key : Pose.Sequence()->GetNotifies()) {
        if (Key.mTime>From && Key.mTime<=To) HunterEffects::Cue(S,Key.mName,A1);
    }
    const auto* Info = Attack(Move);
    if (!Info) return;
    for (int I=0; I<3; ++I) {
        const auto& Span = Info->Hits[I];
        if (!Span.End || To*60 < Span.Begin || From*60 >= Span.End) continue;
        if (Visual && Move!=128) {
            Visual->Style(Move,HunterEffects::Level(S),Countered());
            float F=To*60.f, Lo=Move==101?53.f:float(Span.Begin), Hi=Move==101?63.f:float(Span.End);
            float A=std::clamp(std::min(F-Lo,Hi-F)*.5f,0.f,1.f);
            float Speed=(B1-B0).Length()/std::max(To-From,1.e-6f);
            if (F>=Lo && F<=Hi && Speed>1.f)
                Visual->Sample(A1,B1,A*A*(3-2*A)*std::min(1.f,Speed/5.f),SampleAge);
            else Visual->Break();
        }
        if (Strike!=I) { Strike=I; Victims.clear(); }
        if (!StrikeTargets(*Player,A0,B0,A1,B1,Active->Damage(*this,Span.Damage),Victims,
            [&](auto Ref,FVector Offset,FVector Normal,FVector Axis,float Damage) {
                if (Move==155 && Countered())
                    AfterCuts.push_back({Ref,Offset,Normal,Axis,Damage*.20f});
            })) continue;
        if (!Active) return;
        if (!Landed) Active->FirstHit(*this);
        Landed = true;
        Log("hit");
    }
}

void FHunterCombat::Advance(float Dt) {
    auto& Pose = Player->Hunter;
    auto* Info = Attack(Move);
    const float Limit = Info ? std::min(Pose.Length(),Info->Recover/60.f)
                             : Dodge(Move) ? std::min(.90f,Pose.Length()) : Pose.Length();
    // Freeze the last sampled combat pose. Only leftover real time counts,
    // so faster playback does not shorten recovery or repeat hits/notifies.
    if (HoldsEnd(Move))
        EndHold+=std::max(0.f,Dt-std::max(0.f,Limit-Age)/Rate);
    const float End = std::min(Limit,Age+Dt*Rate);
    // Substeps keep high-speed blade arcs and wall sweeps even at low display FPS.
    while (Age<End) {
        float Prev = Age;
        Age = std::min(End,Age+1.f/120.f);
        SampleAge=(End-Age)/Rate;
        Sweep(Prev,Age);
        if (!Active) return;
    }
    if (Buffered!=A::None) {
        BufferTime -= Dt;
        if (BufferTime < -Epsilon) Buffered=A::None;
        else if (auto Next=Resolve(Buffered)) { Request(Next); return; }
    }
    if (Age+Epsilon < Limit || (HoldsEnd(Move) && EndHold+Epsilon<AttackEndHold)) return;
    if (Hammer && (QueuedSwings || RepeatBasic) && Move>=1101 && Move<=1103) {
        if (QueuedSwings) --QueuedSwings;
        Aim=Cursor;
        Request(NextBasic);
        return;
    }
    if (int Next=Active->FollowUp(*this)) { Request(Next); return; }
    auto Pending = Buffered;
    Active->EndAbility();
    if (auto Next=Resolve(Pending)) Request(Next);
}

// Bound to the confirmed victim, never to subsequent blade overlaps.
void FHunterCombat::TickAfterCuts(float Dt) {
    constexpr float Times[]{.20f,.32f,.44f};
    for (auto& Cut:AfterCuts) {
        Cut.Elapsed+=Dt;
        while (Cut.Next<3 && Cut.Elapsed+Epsilon>=Times[Cut.Next]) {
            auto* Target=Cut.Target.Get();
            if (!Target || Target->GetWorld()!=Player->GetWorld() || !Targetable(*Target)) {
                Cut.Next=3; break;
            }
            auto* S=UAbilitySystemComponent::Find(Target);
            auto* Stats=static_cast<UCharacterBaseAttributeSet*>(S->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute()));
            if (!Stats || Stats->GetHealth()<=0) { Cut.Next=3; break; }
            ++Cut.Next;
            auto Spec=Asc->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Data_Damage,Cut.Damage);
            Spec.bHasHitLocation=true;
            Spec.HitLocation=Target->GetActorLocation()+Cut.Offset;
            bool Applied=false;
            Asc->ApplyGameplayEffectSpecToTarget(Spec,S,&Applied);
            if (Applied) Contact(Spec.HitLocation,Cut.Normal,Cut.Axis,Cut.Next);
        }
    }
    AfterCuts.erase(std::remove_if(AfterCuts.begin(),AfterCuts.end(),
        [](const auto& Cut){return Cut.Next==3;}),AfterCuts.end());
}

FHunterCombatView FHunterCombat::View() const {
    if (!Ready()) return {};
    auto& S=*Asc.Get();
    FGameplayTagContainer Tags; Tags.AddTag(WireCooldown);
    return {true,Hammer,ParryAvailable(),Countered(),Landed,Whirlwind,
        Move%Bank,ChargeLevel(),HunterEffects::Level(S),Quick,
        HunterEffects::Spirit(S),ColorTime,S.GetCooldownTimeRemaining(Tags),
        Move==Charging && Active ? static_cast<GA_GrajiCharge*>(Active)->Elapsed : 0.f};
}

void FHunterCombat::Tick(float Dt) {
    if (Visual) Visual->AgeBy(Dt);
    struct FPublish {
        FHunterCombat& Combat;
        ~FPublish(){ if (auto* Fx=Combat.Effects()) Fx->Publish(); }
    } Publish{*this};
    if (!Ready()) return;
    ColorTime=Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime;
    if (!ReceivedInput) Interrupt();
    if (!Active && NextBasic!=1101 && (ComboGrace-=Dt)<=0) NextBasic=1101;
    ReceivedInput = false;
    if (Player->GetWorld()->GetInputTarget()!=Player) { Interrupt(); return; }
    auto& Pose = Player->Hunter;
    auto& S = *Asc.Get();
    const bool Dead = S.HasMatchingGameplayTag(TAG_State_Dead);
    if (Dead || S.HasMatchingGameplayTag(TAG_Character_State_Dead)) AfterCuts.clear();
    else TickAfterCuts(Dt);
    if (Dead && !Reacting) React();
    if (Blocked()) Interrupt();
    if (ColorTime>0 && (ColorTime-=Dt)<=0) {
        HunterEffects::Change(S,0,-1);
        ColorTime = HunterEffects::Level(S)>0 ? LevelSeconds : 0.f;
        Log("fade");
    }
    auto& Saved=S.GetAttributeSet<UHunterAttributeSet>()->Loadout;
    Saved.ColorTime=ColorTime;
    if (Move==Charging) { ChargeTick(Dt); return; }
    if (Reacting) {
        Age = std::min(Age+Dt,Pose.Length());
        Pose.Sample(Age,false);
        if (Dead || Age < std::min(.45f,Pose.Length())) return;
        Reacting=false;
        Log("recover");
    }
    if (Active) { Advance(Dt); return; }
    auto Velocity = Player->GetCharacterMovement()->GetVelocity();
    float Speed = std::hypot(Velocity.x,Velocity.y);
    int Desired = Speed > .15f ? 4 : 1;
    if (Locomotion != Desired) {
        if (!Pose.Play(Desired,Hammer)) return;
        Locomotion = Desired;
        Age = 0;
    }
    Age = std::fmod(Age+Dt*(Desired==4 ? Speed/4.31f : 1.f),std::max(.01f,Pose.Length()));
    Pose.Sample(Age,false);
}

Core::FString FHunterCombat::Status() const {
    if (!Ready()) return {};
    auto& S = *Asc.Get();
    if (Hammer) return std::format("Graji HP={:.0f} clip={} charge={} walking={} hit={}",
        S.GetAttributeSet<UHunterAttributeSet>()->GetHealth(),Move%Bank,Move==Charging?ChargeLevel():0,Following,Landed);
    constexpr const char* Colors[]{"None","White","Yellow","Red"};
    auto* Info = Attack(Move);
    const char* Hint = S.HasMatchingGameplayTag(TAG_State_Dead) ? "DEAD" :
        Reacting ? "HURT" : Move==152 ? "DRAW LMB/MB4 (J/K)" : Move==151 ? "Sheathing" :
        Info && Age*60+.001f>=Info->Link ? "LINK" : !Active ? "Ready" : "";
    auto Result = LastResult;
    if (Counter(Move) && Active && Active->IsActive()) {
        const bool Window = ParryAvailable();
        Result = std::format("{} {} / {}{}",Move,Countered() ? "COUNTER" : Window ? "OPEN" : "FAIL",
            Landed ? "HIT" : Age*60 >= Info->Hits[0].End ? "MISS" : "...",
            Move!=155 ? "" : Countered() ? " #63" : Window ? "" : " #62");
    }
    return std::format("Yado HP={:.0f} Spirit={:.0f} {} QS={} | {} {} | {}",
        S.GetAttributeSet<UHunterAttributeSet>()->GetHealth(),HunterEffects::Spirit(S),
        Colors[HunterEffects::Level(S)], Quick, Move, Hint, Result);
}
void FHunterCombat::Log(const char* Reason) const {
    auto Pos = Player->GetActorLocation();
    MACAW_LOG(LogHunter,Log,"f={:.0f} {} move={} age={:.1f} counter={} hit={} strike={} xy=({:.3f},{:.3f}) {}",
        Player->GetWorld()->GetTimeSeconds()*60,Reason,Move,Age*60,Countered(),Landed,Strike,Pos.x,Pos.y,Status());
}
Core::FString FHunterCombat::Capture() const {
    if (!Ready()) return {};
    auto& S = *Asc.Get();
    return std::format("Yado1 {} {} {} {} {}",S.GetAttributeSet<UHunterAttributeSet>()->GetHealth(),
        HunterEffects::Spirit(S),HunterEffects::Level(S),Quick,ColorTime);
}
bool FHunterCombat::Restore(const Core::FString& Value) {
    if (!Ready()) return false;
    std::istringstream In(Value);
    std::string Version;
    float Health,Gauge,Remaining;
    int Level,Skill;
    if (!(In >> Version >> Health >> Gauge >> Level >> Skill >> Remaining) || Version!="Yado1" ||
        !(Health>=0 && Health<=150 && Gauge>=0 && Gauge<=100 && Level>=0 && Level<=3 &&
          Skill>=0 && Skill<=3 && Remaining>=0 && Remaining<=LevelSeconds)) return false;
    Interrupt();
    auto& S = *Asc.Get();
    S.GetAttributeSet<UHunterAttributeSet>()->SetHealth(Health);
    HunterEffects::Change(S,Gauge-HunterEffects::Spirit(S),Level-HunterEffects::Level(S));
    ColorTime = Remaining;
    Quick = S.GetAttributeSet<UHunterAttributeSet>()->Loadout.Quick = Skill;
    S.GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime=Remaining;
    if (!Health) S.AddLooseGameplayTag(TAG_State_Dead);
    Log("restore");
    return true;
}
}
