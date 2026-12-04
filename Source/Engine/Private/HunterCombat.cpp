#include "Engine/HunterCombat.h"
#include "Engine/ATestCharacter.h"
#include "Engine/APlayerController.h"
#include "Engine/Component/USpringArmComponent.h"
#include "Engine/ULevel.h"
#include "Engine/AbilitySystem/GA_Yado.h"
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
namespace {
    DEFINE_LOG_CATEGORY_STATIC(LogHunter, Log, All);
    DEFINE_GAMEPLAY_TAG(Yado, "Ability.Hunter.Yado");
    DEFINE_GAMEPLAY_TAG(Busy, "State.Hunter.Busy");
    using A = ECombatAction;
    constexpr float Entry[]{1.40f, 1.25f, 1.05f, .80f};
    constexpr float BufferSeconds = .35f, LevelSeconds = 75.f;
    constexpr float ForesightFrames = 34, IaiFrames = 17, EvadeFrames = 20;
    constexpr float Epsilon = .00001f;

    // Team tuning, in source frames at 60 Hz. Separate spans are separate strikes.
    struct FSpan { int Begin{}, End{}; float Damage{}; };
    struct FMove { int Id, Link, Recover; float Cost; FSpan Hits[3]; };
    constexpr FMove Moves[]{
        {101,70,112,0,{{49,69,13}}}, {102,66,102,0,{{45,65,12}}},
        {103,48,86,0,{{23,44,12}}},
        {104,33,78,0,{{14,32,8}}}, {105,32,78,0,{{12,31,10}}},
        {106,65,104,15,{{44,64,16}}}, {107,48,88,15,{{22,47,18}}},
        {108,101,145,15,{{11,26,7},{31,48,7},{77,100,13}}},
        {109,75,130,15,{{22,49,26}}},
        {147,86,132,0,{{62,85,18}}},
        {154,46,99,0,{{8,22,9},{29,45,13}}},
        {155,58,125,0,{{18,42,16}}}
    };
    const FMove* Attack(int Motion) {
        for (auto& Info : Moves) if (Info.Id == Motion) return &Info;
        return nullptr;
    }
    float Cost(int Motion) {
        auto* Info = Attack(Motion);
        return Info ? Info->Cost : 0.f;
    }
    bool Dodge(int Motion) { return Motion >= 10 && Motion <= 13; }
    bool Counter(int Motion) { return Motion == 147 || Motion == 155; }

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
    bool StrikeTargets(ATestCharacter& Player, FVector A0, FVector B0, FVector A1, FVector B1,
                       float Damage, Core::TArray<CoreUObject::TObjectRef<AActor>>& Seen) {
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
            auto* Part = BladeContact(HurtVolume(*Target), A0,B0,A1,B1,Point);
            if (!Part || Obstructed(Player,*Target,Player.GetActorLocation(),Point,.02f)) continue;
            Seen.push_back(Ref);
            auto* ASC = UAbilitySystemComponent::Find(Target);
            auto* Stats = ASC->GetAttributeSet<UCharacterBaseAttributeSet>();
            bool Applied = false;
            if (Stats && Stats->GetHealth()>0) {
                auto Spec = Source->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
                Spec.SetSetByCallerMagnitude(TAG_Data_Damage,Damage);
                Spec.bHasHitLocation = true;
                Spec.HitLocation = Point;
                Source->ApplyGameplayEffectSpecToTarget(Spec,ASC,&Applied);
            }
            MACAW_LOG(LogHunter,Log,"blade contact part={} damageApplied={}",Part,Applied);
            Player.Combat.Contact(Point);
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

GA_Yado::GA_Yado() {
    AbilityTags.AddTag(Yado);
    ActivationOwnedTags.AddTag(Busy);
    ActivationBlockedTags.AddTag(TAG_State_Dead);
    ActivationBlockedTags.AddTag(TAG_Character_State_Stunned);
    ActivationBlockedTags.AddTag(TAG_Character_State_Dead);
}

EAbilityActivationResult GA_Yado::CanActivateAbility() const {
    auto R = UGameplayAbility::CanActivateAbility();
    if (R != EAbilityActivationResult::Success) return R;
    auto* P = CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    if (!P || !P->Combat.Ready() || !P->Combat.Requested || P->Combat.Blocked())
        return EAbilityActivationResult::Failed;
    if (HunterEffects::Spirit(*GetAbilitySystemComponent()) + Epsilon < Cost(P->Combat.Requested))
        return EAbilityActivationResult::CannotAffordCost;
    return R;
}

void GA_Yado::ActivateAbility(const FGameplayEventData*) {
    auto& P = *CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    auto& C = P.Combat;
    int M = C.Requested;
    if (!CommitAbility() || !P.Hunter.Play(M)) { CancelAbility(); return; }
    P.GetCharacterMovement()->StopMovementImmediately();
    if (C.Aim.LengthSquared() > .01f && !Dodge(M) && M != 152 && M != 153) {
        auto T = P.GetActorTransform();
        T.mRotation = FQuat{FRotator{0, std::atan2(C.Aim.y,C.Aim.x)*57.2957795f, 0}};
        P.SetActorTransform(T);
    }
    C.Move = M;
    C.Active = this;
    C.Age = 0;
    C.Locomotion = 0;
    C.Rate = M == 151 ? P.Hunter.Length() / Entry[C.Quick] : 1.f;
    auto& ASC = *GetAbilitySystemComponent();
    const float Gauge = HunterEffects::Spirit(ASC);
    C.CounterReady = M == 155 || (M == 147 && Gauge > Epsilon);
    C.Countered = C.Landed = false;
    C.Strike = -1;
    C.Victims.clear();
    HunterEffects::Change(ASC, M == 147 ? -Gauge : -Cost(M));
    P.Hunter.Sample(0,false);
    C.Log("begin");
}

void GA_Yado::OnEndAbility(bool Cancelled) {
    if (auto* P = CoreUObject::Cast<ATestCharacter>(GetAvatarActor()); P && P->Combat.Active == this)
        P->Combat.Finish(Cancelled);
}

bool FHunterCombat::Init(ATestCharacter& Owner) {
    if (Ready()) return true;
    auto* S = UAbilitySystemComponent::Find(&Owner);
    if (!S || !Owner.Hunter.Init(Owner)) return false;
    Player = &Owner;
    Asc = CoreUObject::MakeObjectRef(S);
    if (!S->GetAttributeSet<UCharacterBaseAttributeSet>()) {
        if (!S->InitAttributeSet<UCharacterBaseAttributeSet>()) return false;
        auto Init = S->MakeOutgoingSpec(GE_CharacterBase_Init::StaticClass());
        Init.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 150.f);
        bool Applied = false;
        S->ApplyGameplayEffectSpecToSelf(Init, &Applied);
        if (!Applied) return false;
    }
    if (!HunterEffects::Init(*S)) return false;
    Grant = S->GiveAbility(GA_Yado::StaticClass());
    if (!Grant.IsValid()) return false;
    if (!S->HasMatchingGameplayTag(TAG_Character_Player)) S->AddLooseGameplayTag(TAG_Character_Player);
    Owner.GetCapsuleComponent()->SetHiddenInGame(true);
    Log("equipped");
    return true;
}
bool FHunterCombat::Ready() const { return Player && Asc.Get() && Grant.IsValid(); }
bool FHunterCombat::Blocked() const {
    return Reacting || Unfocused || Asc->HasMatchingGameplayTag(TAG_State_Dead) ||
        Asc->HasMatchingGameplayTag(TAG_Character_State_Dead) || Asc->HasMatchingGameplayTag(TAG_Character_State_Stunned);
}
bool FHunterCombat::Locked() const { return Ready() && (Active || Blocked()); }

void FHunterCombat::Finish(bool Cancelled) {
    PendingClick = {};
    if (Counter(Move)) {
        LastResult = std::format("{} {} / {}{}", Move, Countered ? "COUNTER" : "FAIL",
            Landed ? "HIT" : "MISS", Move != 155 ? "" : Countered ? " #63" : " #62");
    }
    Log(Cancelled ? "cancel" : "end");
    Active = nullptr;
    Move = Locomotion = 0;
    Age = 0;
    Victims.clear();
    CounterReady = Countered = Landed = false;
    Buffered = A::None;
}
void FHunterCombat::Interrupt() {
    PendingClick = {};
    if (Active) Active->CancelAbility();
    Buffered = A::None;
}
void FHunterCombat::Stop() {
    if (!Ready()) return;
    Interrupt();
    if (Asc->GetOwner() == Player) {
        Asc->ClearAbility(Grant);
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
    if (Edge != ECombatEdge::Press) return;
    if (Button == A::Inspect) { Log("inspect"); return; }
    if (Blocked()) return;
    if (Button == A::Face) { FaceOpponent(*Player,!Active || Move==152); Log("face"); return; }
    if (Button == A::QuickSheath) { Quick = (Quick+1)%4; Log("quick"); return; }
    Aim = Direction;
    if (Button == A::Equip) { Interrupt(); Regen = 0; Log("equip Yado"); return; }
    if (Button == A::Evade && !Dodge(Move)) {
        const float Yaw = Player->GetActorTransform().GetRotator().yaw * .0174532925f;
        float X = Aim.x*std::cos(Yaw) + Aim.y*std::sin(Yaw);
        float Y = Aim.y*std::cos(Yaw) - Aim.x*std::sin(Yaw);
        Interrupt();
        Request(std::abs(X)>=std::abs(Y) ? (X>=0 ? 10:13) : (Y>0 ? 12:11));
        return;
    }
    Buffered = A::None;
    if (int M = Resolve(Button)) { Request(M); return; }
    if ((Attack(Move) || Dodge(Move)) && (Button == A::Primary || Button == A::Secondary ||
        Button == A::Special || Button == A::Weapon || Button == A::Fade)) {
        Buffered = Button;
        BufferTime = BufferSeconds;
    }
}

int FHunterCombat::Resolve(A Button) const {
    if (Move == 152) return Button == A::Primary ? 154 : Button == A::Weapon ? 155 : 0;
    const auto* Info = Attack(Move);
    if (Active && (!Info || Age*60 + .001f < Info->Link)) return 0;
    switch (Button) {
    case A::Counter: return Info && Move != 147 && Move != 109 ? 147 : 0;
    case A::Special: return Info ? 151 : 0;
    case A::Secondary: return 104;
    case A::Fade: return 103;
    case A::Primary:
        if (Move == 101 || Move == 105) return 102;
        if (Move == 102) return 104;
        if (Move == 104) return 105;
        return 101;
    case A::Weapon:
        if (Move == 147 && Countered && Landed) return 109; // Roundslash loadout
        if (Move == 155 && Countered) return 108;
        if (Move >= 106 && Move <= 108) return Move+1;
        return 106;
    default: return 0;
    }
}
void FHunterCombat::Request(int M) {
    Buffered = A::None;
    if (HunterEffects::Spirit(*Asc.Get()) + Epsilon < Cost(M)) { Log("low spirit"); return; }
    if (Active) Active->EndAbility();
    Requested = M;
    const auto Result = Asc->TryActivateAbility(Grant);
    Requested = 0;
    if (Result != EAbilityActivationResult::Success) Log(ToString(Result));
}

void FHunterCombat::Upgrade() {
    HunterEffects::Change(*Asc.Get(),0,1);
    ColorTime = LevelSeconds;
}
bool FHunterCombat::TryDefend() {
    if (!Ready() || !Active || Blocked()) return false;
    if (Dodge(Move) && Age*60 < EvadeFrames) { Log("evade"); return true; }
    if (!CounterReady || Countered || Age*60 >= (Move==147 ? ForesightFrames : IaiFrames)) return false;
    Countered = true; // one incoming strike, other strikes remain live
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
        Regen = ColorTime = 0;
        HunterEffects::Change(*Asc.Get(), -100, -3);
    }
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->Hunter.Play(-1);
    Log("hurt");
}
void FHunterCombat::Contact(FVector Point) {
    HunterEffects::Cue(*Asc.Get(),"Hunter.Contact",Point);
}

void FHunterCombat::Sweep(float From, float To) {
    auto& Pose = Player->Hunter;
    FVector A0,B0,A1,B1;
    Pose.Blade(A0,B0);
    Pose.Sample(To,true);
    Pose.Blade(A1,B1);
    auto& S = *Asc.Get();
    for (const auto& Key : Pose.Sequence()->GetNotifies()) {
        if (Key.mTime>From && Key.mTime<=To) HunterEffects::Cue(S,Key.mName,A1);
    }
    const auto* Info = Attack(Move);
    if (!Info) return;
    for (int I=0; I<3; ++I) {
        const auto& Span = Info->Hits[I];
        if (!Span.End || To*60 < Span.Begin || From*60 >= Span.End) continue;
        if (Strike!=I) { Strike=I; Victims.clear(); }
        const float Base = Move==155 && Countered ? 42.f : Span.Damage;
        const float Damage = Base*(1.f + .1f*HunterEffects::Level(S));
        if (!StrikeTargets(*Player,A0,B0,A1,B1,Damage,Victims)) continue;
        if (!Landed) {
            if (Move>=101 && Move<=105) HunterEffects::Change(S,25);
            if (Move==147 && Countered) HunterEffects::Change(S,100);
            if (Move==155 && Countered) HunterEffects::Change(S,30);
            if (Move==109) Upgrade();
            if (Move==154) Regen = 10.f;
        }
        Landed = true;
        Log("hit");
    }
}

void FHunterCombat::Advance(float Dt) {
    auto& Pose = Player->Hunter;
    auto* Info = Attack(Move);
    const float Limit = Info ? std::min(Pose.Length(),Info->Recover/60.f)
                             : Dodge(Move) ? std::min(.90f,Pose.Length()) : Pose.Length();
    const float End = std::min(Limit,Age+Dt*Rate);
    // Substeps keep high-speed blade arcs and wall sweeps even at low display FPS.
    while (Age<End) {
        float Prev = Age;
        Age = std::min(End,Age+1.f/120.f);
        Sweep(Prev,Age);
    }
    if (Buffered!=A::None) {
        BufferTime -= Dt;
        if (BufferTime < -Epsilon) Buffered=A::None;
        else if (auto Next=Resolve(Buffered)) { Request(Next); return; }
    }
    if (Age+Epsilon < Limit) return;
    if (Move==151) { Request(152); return; }
    if (Move==152) { Request(153); return; }
    auto Pending = Buffered;
    Active->EndAbility();
    if (auto Next=Resolve(Pending)) Request(Next);
}

void FHunterCombat::Tick(float Dt) {
    if (!Ready()) return;
    if (!ReceivedInput) Interrupt();
    ReceivedInput = false;
    if (Player->GetWorld()->GetInputTarget()!=Player) { Interrupt(); return; }
    auto& Pose = Player->Hunter;
    auto& S = *Asc.Get();
    const bool Dead = S.HasMatchingGameplayTag(TAG_State_Dead);
    if (Dead && !Reacting) React();
    if (Blocked()) Interrupt();
    if (Regen > 0) {
        HunterEffects::Change(S,5.f*std::min(Dt,Regen));
        Regen -= Dt;
    }
    if (ColorTime>0 && (ColorTime-=Dt)<=0) {
        HunterEffects::Change(S,0,-1);
        ColorTime = HunterEffects::Level(S)>0 ? LevelSeconds : 0.f;
        Log("fade");
    }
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
        if (!Pose.Play(Desired)) return;
        Locomotion = Desired;
        Age = 0;
    }
    Age = std::fmod(Age+Dt*(Desired==4 ? Speed/4.31f : 1.f),std::max(.01f,Pose.Length()));
    Pose.Sample(Age,false);
}

Core::FString FHunterCombat::Status() const {
    if (!Ready()) return {};
    auto& S = *Asc.Get();
    constexpr const char* Colors[]{"None","White","Yellow","Red"};
    auto* Info = Attack(Move);
    const char* Hint = S.HasMatchingGameplayTag(TAG_State_Dead) ? "DEAD" :
        Reacting ? "HURT" : Move==152 ? "DRAW LMB/MB4 (J/K)" : Move==151 ? "Sheathing" :
        Info && Age*60+.001f>=Info->Link ? "LINK" : !Active ? "Ready" : "";
    auto Result = LastResult;
    if (Counter(Move) && Active && Active->IsActive()) {
        const bool Window = CounterReady && Age*60 < (Move==147 ? ForesightFrames : IaiFrames);
        Result = std::format("{} {} / {}{}",Move,Countered ? "COUNTER" : Window ? "OPEN" : "FAIL",
            Landed ? "HIT" : Age*60 >= Info->Hits[0].End ? "MISS" : "...",
            Move!=155 ? "" : Countered ? " #63" : Window ? "" : " #62");
    }
    return std::format("Yado HP={:.0f} Spirit={:.0f} {} QS={} | {} {} | {}",
        S.GetAttributeSet<UCharacterBaseAttributeSet>()->GetHealth(),HunterEffects::Spirit(S),
        Colors[HunterEffects::Level(S)], Quick, Move, Hint, Result);
}
void FHunterCombat::Log(const char* Reason) const {
    auto Pos = Player->GetActorLocation();
    MACAW_LOG(LogHunter,Log,"f={:.0f} {} move={} age={:.1f} counter={} hit={} strike={} xy=({:.3f},{:.3f}) {}",
        Player->GetWorld()->GetTimeSeconds()*60,Reason,Move,Age*60,Countered,Landed,Strike,Pos.x,Pos.y,Status());
}
Core::FString FHunterCombat::Capture() const {
    if (!Ready()) return {};
    auto& S = *Asc.Get();
    return std::format("Yado1 {} {} {} {} {}",S.GetAttributeSet<UCharacterBaseAttributeSet>()->GetHealth(),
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
    S.GetAttributeSet<UCharacterBaseAttributeSet>()->SetHealth(Health);
    HunterEffects::Change(S,Gauge-HunterEffects::Spirit(S),Level-HunterEffects::Level(S));
    ColorTime = Remaining;
    Quick = Skill;
    if (!Health) S.AddLooseGameplayTag(TAG_State_Dead);
    Log("restore");
    return true;
}
}
