#include "Engine/AbilitySystem/GA_HunterStance.h"
#include "Engine/HunterVfx.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AProjectGameModeBase.h"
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
    DEFINE_LOG_CATEGORY_STATIC(LogHunter, Log, All);
    DEFINE_GAMEPLAY_TAG(HammerEquippedTag, "Equipment.Weapon.Hammer");
    void FaceOpponent(ATestCharacter& P, bool TurnBody) {
        auto* World = P.GetWorld();
        float Distance = 24.f*24.f;
        FVector Direction{};
        for (auto* Level : World->GetActiveLevels()) {
            if (!Level) continue;
            for (const auto& Enemy : Level->GetActors()) {
                if (!Enemy || Enemy->IsPendingDestroy() || !Enemy->IsVisible() ||
                    !CanTarget(*Enemy)) continue;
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

void GA_HunterStance::ActivateAbility(const FGameplayEventData*) {
    auto* Pawn = CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    if (!Pawn || !Init(*Pawn)) CancelAbility();
}
void GA_HunterStance::OnEndAbility(bool) { Stop(); }

bool GA_HunterStance::Init(ATestCharacter& Owner) {
    if (Ready()) return true;
    auto* S = UAbilitySystemComponent::Find(&Owner);
    if (!S || !Owner.Hunter.Init(Owner)) return false;
    Player = &Owner;
    Asc = CoreUObject::MakeObjectRef(S);
    if (!S->GetAttributeSet<UHunterAttributeSet>()) {
        auto* Stats = S->InitAttributeSet<UHunterAttributeSet>();
        if (!Stats) {
            return false;
        }
        // 최초 생성한 장비에만 스폰 정책 적용. 기존 PlayerState를 쓰는 재빙의는 저장된 장비 사용
        if (const auto* Field = CoreUObject::Cast<AFieldGameMode>(Owner.GetWorld()->GetAuthGameMode())) {
            Stats->Loadout.Hammer = Field->ShouldStartWithHammer();
        }
        auto Init = S->MakeOutgoingSpec(GE_CharacterBase_Init::StaticClass());
        Init.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 150.f);
        bool Applied = false;
        S->ApplyGameplayEffectSpecToSelf(Init, &Applied);
        if (!Applied) return false;
    }
    if (!HunterEffects::Init(*S)) return false;
    EchoHandle = S->GiveAbility(GA_HunterAfterCuts::StaticClass());
    if (!EchoHandle.IsValid()) return false;
    if (!S->GiveAbility(GA_HunterSound::StaticClass()).IsValid()) return false;
    // GiveAbility reuses the PlayerState spec on repossession.
    for (int EntryMotion : {101,103,104,106,147,151,128,1101,1104,1106,1108,1109,Charging,1111,1134,10}) {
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
    auto Loadout=S->GetAttributeSet<UHunterAttributeSet>()->Loadout;
    Quick=Loadout.Quick;
    ColorTime=Loadout.ColorTime;
    if (Loadout.Hammer) Equip(true);
    HitStunListener = S->RegisterGameplayTagEvent(TAG_Character_State_Stunned).Add(
        [this](const FGameplayTag&, Int32 Count) {
            if (!Ready() || Asc->HasMatchingGameplayTag(TAG_State_Dead)) return;
            if (Count > 0) React();
        });
    DeathListener = S->RegisterGameplayTagEvent(TAG_State_Dead).Add(
        [this](const FGameplayTag&, Int32 Count) {
            if (!Ready() || (Count > 0) != Asc->HasMatchingGameplayTag(TAG_State_Dead)) return;
            if (Count > 0) React();
            else {
                ClearHitEffects();
                Player->Hunter.EndGroundDeath();
                Player->HunterInput = {};
                Age = 0;
                Locomotion = 0;
            }
        });
    if (S->HasMatchingGameplayTag(TAG_State_Dead) || S->HasMatchingGameplayTag(TAG_Character_State_Stunned)) React();
    return true;
}
bool GA_HunterStance::Ready() const { return Player && Asc.Get() && !Skills.empty(); }
bool GA_HunterStance::Blocked() const {
    return Unfocused || Asc->HasMatchingGameplayTag(TAG_State_Dead) ||
        Asc->HasMatchingGameplayTag(TAG_Character_State_Dead) || Asc->HasMatchingGameplayTag(TAG_Character_State_Stunned);
}
bool GA_HunterStance::Locked() const { return Ready() && ((Active && Move!=Charging) || Blocked()); }

void GA_HunterStance::Finish(bool Cancelled) {
    if (Visual) Visual->Break();
    Player->HunterInput.ClearClick();
    if (Counter(Move)) {
        LastResult = std::format("{} {} / {}{}", Move, Countered() ? "COUNTER" : "FAIL",
            Landed ? "HIT" : "MISS", Move != 155 ? "" : Countered() ? " #63" : " #62");
    }
    if (Cancelled) { Following=RepeatBasic=Whirlwind=false; NextBasic=1101; QueuedSwings=0; }
    Active = nullptr;
    Move = Locomotion = 0;
    Age = 0;
    ClearDefense();
    Landed = false;
    Buffered = A::None;
}
void GA_HunterStance::Interrupt() {
    QueuedSwings=0;
    NextBasic=1101;
    Whirlwind=false;
    Following=RepeatBasic=false;
    Player->HunterInput.ClearClick();
    if (Active) Active->CancelAbility();
    ClearDefense();
    Buffered = A::None;
}
void GA_HunterStance::Stop() {
    FHunterInput::ReleasePointer(this);
    ClearRegen();
    if (!Ready()) return;
    Asc->RegisterGameplayTagEvent(TAG_Character_State_Stunned).Remove(HitStunListener);
    Asc->RegisterGameplayTagEvent(TAG_State_Dead).Remove(DeathListener);
    Player->Hunter.EndGroundDeath();
    Interrupt();
    if (Hammer) {
        Equip(false);
        Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.Hammer=true;
    }
    if (Visual) Player->RemoveComponent(Visual.Get());
    if (Asc->GetOwner() == Player) {
        for (const auto& Skill:Skills) Asc->ClearAbility(Skill.second);
        Asc->RemoveLooseGameplayTag(TAG_Character_Player);
    }
    if (auto* Cuts = Echo()) Cuts->CancelAbility();
    Asc->ClearAbility(EchoHandle);
    Skills.clear();
    Player = nullptr;
    Asc = {};
}

void GA_HunterStance::BeginInput() {
    Unfocused = false;
    ReceivedInput = true;
    const auto& Loadout = Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout;
    Quick = Loadout.Quick;
    ColorTime = Loadout.ColorTime;
    if (Hammer != Loadout.Hammer) Equip(Loadout.Hammer);
}

void GA_HunterStance::Action(A Button, ECombatEdge Edge, FVector Direction) {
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
    if (Blocked()) return;
    if (Button == A::Face) { FaceOpponent(*Player,!Active || Move==152); return; }
    if (Button == A::QuickSheath) { Quick = (Quick+1)%4; Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.Quick=Quick; return; }
    Aim = Direction;
    if (Button == A::Equip) { Equip(!Hammer); return; }
    if (Button == A::Evade && !Dodge(Move)) {
        const int Motion = Hammer ? 1010 : FHunterActionSelector::Evade(Hammer, Player->GetActorTransform().GetRotator().yaw, Direction);
        Request(Motion);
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
    if (!Hammer && Active && FHunterActionSelector::SwordCombo(Move,Button)) {
        Buffered=Button;
        BufferTime=Player->Hunter.Length()/Rate + BufferSeconds;
        return;
    }
    if ((Attack(Move) || Move==138 || Dodge(Move)) && (Button == A::Primary || Button == A::Secondary ||
        Button == A::Kick || Button == A::Special || Button == A::Weapon || Button == A::Fade)) {
        Buffered = Button;
        BufferTime = HoldsEnd(Move) && Button!=A::Special
            ? Player->Hunter.Length()/Rate + AttackEndHold + BufferSeconds : BufferSeconds;
    }
}

int GA_HunterStance::Resolve(A Button) const {
    if (!Hammer && Active) {
        if (Move==147 && Button==A::Weapon && Countered() && Landed)
            return Age*60+.001f>=Attack(Move)->Link ? 109 : 0;
        if (int Next=FHunterActionSelector::SwordCombo(Move,Button)) {
            if (Move==151) return 0; // finish sheathing before consuming the buffered draw
            const auto* Current=Attack(Move);
            return (!Current || Age*60+.001f>=Current->Link) ? Next : 0;
        }
    }
    if (HoldsEnd(Move) && (Hammer || (Button!=A::Counter && Button!=A::Special)) &&
        EndHold+Epsilon<AttackEndHold) return 0;
    const auto* Info = Attack(Move);
    if (Move!=152 && Active && (!Info || Age*60+.001f<Info->Link)) return 0;
    if (Move==128) return 0; // Wire owns the follow-up. Evade is handled before Resolve.
    return FHunterActionSelector::Resolve({Hammer,Landed,Countered(),Move,NextBasic,Turns},Button);
}
void GA_HunterStance::Request(int M) {
    Buffered = A::None;
    auto Skill=Skills.find(SkillFor(M));
    if (Skill==Skills.end() || Blocked()) return;
    if (Active && Active->GetClass()==Skill->first && M!=128) {
        Active->ContinuePhase(M);
        return;
    }
    FGameplayEventData Request;
    Request.Variant = M;
    Request.Direction = Aim;
    Asc->TryActivateAbility(Skill->second, &Request);
}

void GA_HunterStance::SetHammerEquipped(bool NewHammer) {
    if (!Ready()) {
        return;
    }
    Equip(NewHammer);
    // 같은 무기를 유지하는 경우에도 인계로 덮인 저장값을 실제 장착과 동기화
    Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.Hammer = Hammer;
}

void GA_HunterStance::Equip(bool NewHammer) {
    if (NewHammer==Hammer) return;
    if (auto* Cuts=Echo(); Cuts && Cuts->IsActive()) Cuts->CancelAbility();
    Interrupt();
    if (!Player->Hunter.Play(1,NewHammer)) { MACAW_LOG(LogHunter,Warning,"missing equipment assets"); return; }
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
    } else {
        FHunterInput::ReleasePointer(this);
        if (PC) PC->SetShowMouseCursor(SavedCursor);
        if (Boom) {
            auto R=Boom->GetControlRotation();
            R.pitch=SavedPitch; Boom->SetControlRotation(R); Boom->SetTargetArmLength(SavedLength);
        }
    }
    if (Visual) Visual->Break(true);
    Hammer=Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.Hammer=NewHammer;
    Locomotion=0;
    ClearRegen();
    LastResult.clear();
    if (Hammer) Asc->AddLooseGameplayTag(HammerEquippedTag);
    else Asc->RemoveLooseGameplayTag(HammerEquippedTag);
}

int GA_HunterStance::ChargeLevel() const { return Move==Charging && Active ? static_cast<GA_GrajiCharge*>(Active)->Stage() : 0; }

int GA_HunterStance::HammerNext(A Button) const {
    return Resolve(Button);
}
void GA_HunterStance::Point(FVector WorldPoint, bool Select) {
    if (!Ready() || !Hammer || Blocked()) return;
    auto Origin=Player->GetActorLocation();
    Cursor=WorldPoint-Origin;
    Cursor.z=0;
    if (!Select) return;
    RepeatBasic=false;
    QueuedSwings=0;
    Buffered=A::None;
    if (Active && Move!=Charging && !Dodge(Move)) Interrupt();
    Following=true; Destination=WorldPoint; Repath=0;
}

void GA_HunterStance::Follow(FVector Manual) {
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

void GA_HunterStance::HandlePointer(const FHunterPointerCommand& Command) {
    if (Buffered==A::Weapon && (!Command.ChargeHeld || Command.ChargeReleased))
        Buffered=A::None;
    const bool Walk=Command.Walk;
    Point(Player->GetActorLocation()+Cursor,Walk);
    if (Walk) {
        Following=true;
        if (Command.Charge) Action(A::Weapon,ECombatEdge::Press,Cursor);
        if (Command.ChargeReleased) Action(A::Weapon,ECombatEdge::Release,{});
        Follow({});
        return;
    }
    if (!Command.RepeatHeld) RepeatBasic=false;
    // A fresh edge starts a channel. The original key owns its release.
    if (!Active && (Command.Spin)) {
        Following=RepeatBasic=false;
        SpinHeld=true;
        Aim=Cursor;
        Turns=0;
        Request(1111);
        Whirlwind=Move==1111;
        return;
    }
    if (Whirlwind) {
        if (Command.SpinReleased) SpinHeld=false;
        Aim=Cursor;
        if (Command.Primary) Action(A::Primary,ECombatEdge::Press,Aim);
        return;
    }
    if (Command.Charge) Action(A::Weapon,ECombatEdge::Press,Cursor);
    if (Command.ChargeReleased) {
        if (Buffered==A::Weapon) Buffered=A::None;
        Action(A::Weapon,ECombatEdge::Release,{});
    }
    if (Command.Primary) {
        Following=false;
        RepeatBasic=(!Active || (Move>=1101 && Move<=1103));
        if (RepeatBasic && Active) QueuedSwings=std::min(2,QueuedSwings+1);
        else Action(A::Primary,ECombatEdge::Press,Cursor);
    }
    if ((QueuedSwings || RepeatBasic) && Buffered==A::None && HammerNext(A::Primary)) {
        if (QueuedSwings) --QueuedSwings;
        Action(A::Primary,ECombatEdge::Press,Cursor);
    }
    Follow({});
}

bool GA_HunterStance::FreeRoundslash(int Motion) const {
    return Motion==109 && Active && Move==147 && Countered() && Landed &&
           Age*60+.001f>=Attack(147)->Link;
}

void GA_HunterStance::EarnSpirit(float Amount) {
    auto& S=*Asc.Get();
    const float Before=HunterEffects::Spirit(S);
    const float Total=Before+Amount;
    const int Steps=std::min(int(Total/100.f),3-int(HunterEffects::Level(S)));
    // At red retain up to one full gauge. Apply overflow before the attribute clamp.
    HunterEffects::Change(S,std::min(100.f,Total-100.f*Steps)-Before,Steps);
    if (Steps>0)
        ColorTime=S.GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime=LevelSeconds;
}

void GA_HunterStance::Upgrade() {
    HunterEffects::Change(*Asc.Get(),0,1);
    ColorTime = Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime = LevelSeconds;
}
bool GA_HunterStance::Countered() const {
    return CounterBoost.IsValid() && Asc && Asc->HasMatchingGameplayTag(Empowered);
}
bool GA_HunterStance::ParryAvailable() const {
    // Guard the exact motion boundary even if the ASC expires effects later this tick.
    return Counter(Move) && DefenseWindow.IsValid() && Asc->HasMatchingGameplayTag(ParryOpen)
        && Age*60 < (Move==147 ? ForesightFrames : IaiFrames);
}
void GA_HunterStance::ClearDefense() {
    ForesightRadius=0;
    if (Asc && DefenseWindow.IsValid()) Asc->RemoveActiveGameplayEffect(DefenseWindow);
    if (Asc && CounterBoost.IsValid()) Asc->RemoveActiveGameplayEffect(CounterBoost);
    DefenseWindow={};
    CounterBoost={};
}
GA_HunterAfterCuts* GA_HunterStance::Echo() const {
    auto* Spec = Asc->FindAbilitySpecFromHandle(EchoHandle);
    return Spec ? static_cast<GA_HunterAfterCuts*>(Spec->Instance.get()) : nullptr;
}

bool GA_HunterStance::TryDefend() {
    return Move!=147 && Active && Active->TryDefend(*this);
}

void GA_HunterStance::ClearHitEffects() {
    FGameplayTagContainer Tags;
    Tags.AddTag(TAG_Hunter_HitProtected);
    Tags.AddTag(TAG_Character_State_Stunned);
    Asc->RemoveActiveEffectsWithGrantedTags(Tags);
}

void GA_HunterStance::React() {
    if (!Ready()) return;
    const bool Dead = Asc->HasMatchingGameplayTag(TAG_State_Dead);
    // The airborne longsword phase animates above a grounded capsule.
    const bool GroundDeath = Dead && Player->GetCharacterMovement()->IsMovingOnGround();
    if (Dead) ++Life;
    Interrupt();
    Age = 0;
    Locomotion = 0;
    if (Dead) {
        ClearHitEffects();
        if (auto* Cuts = Echo(); Cuts && Cuts->IsActive()) Cuts->CancelAbility();
        if (Visual) Visual->Break(true);
        ClearRegen();
        ColorTime = Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime = 0;
        HunterEffects::Change(*Asc.Get(), -100, -3);
    }
    Player->GetCharacterMovement()->StopMovementImmediately();
    if (GroundDeath && Player->Hunter.BeginGroundDeath()) {
        return;
    }
    if (!Dead || !Player->IsGrabbed()) Player->Hunter.Play(-1,Hammer);
}
UHunterVfx* GA_HunterStance::Effects() const { return Visual.Get(); }
GA_HunterStance::FCueSnapshot GA_HunterStance::CueSnapshot() const {
    return {EchoContact?EchoMotion:Move,HunterEffects::Level(*Asc.Get()),EchoContact,Active?Active->HitWindows().Begins:0,Hammer,Countered(),ContactNormal,ContactAxis};
}
void GA_HunterStance::Contact(FVector Point,FVector Normal,FVector Direction,int Echo,bool ViaEffect) {
    ContactNormal=Normal;
    ContactAxis=Direction;
    EchoContact=Echo;
    if (ViaEffect) {
        auto Contact=Asc->MakeOutgoingSpec(GE_HunterBladeContact::StaticClass());
        Contact.bHasHitLocation=true;
        Contact.HitLocation=Point;
        Asc->ApplyGameplayEffectSpecToSelf(Contact);
    } else HunterEffects::Cue(*Asc.Get(),"Hunter.Contact",Point);
    EchoContact=0;
}

FHunterView GA_HunterStance::View() const {
    if (!Ready()) return {};
    auto& S=*Asc.Get();
    FGameplayTagContainer Tags; Tags.AddTag(WireCooldown);
    FHunterView Snapshot{true,Hammer,ParryAvailable(),Countered(),Landed,Whirlwind,
        Move%Bank,ChargeLevel(),HunterEffects::Level(S),Quick,
        HunterEffects::Spirit(S),ColorTime,S.GetCooldownTimeRemaining(Tags),
        Move==Charging && Active ? static_cast<GA_GrajiCharge*>(Active)->Elapsed : 0.f,
        S.GetAttributeSet<UHunterAttributeSet>()->GetStamina(), S.GetAttributeSet<UHunterAttributeSet>()->GetMaxStamina()};
    Snapshot.WireDuration = WireCooldownSeconds;
    Snapshot.ColorDuration = LevelSeconds;
    if (const auto Evade = Skills.find(SkillFor(10)); Evade != Skills.end()) {
        if (const auto* Spec = S.FindAbilitySpecFromHandle(Evade->second); Spec && Spec->Instance) {
            Snapshot.HasEvadeStamina = Spec->Instance->CheckCost();
        }
    }
    const int WeaponMove = Hammer ? 0 : Resolve(A::Weapon);
    if (!Hammer) {
        const int SpiritSlash = WeaponMove >= 106 && WeaponMove <= 109 ? WeaponMove : 106;
        Snapshot.HasSpiritSlashResource = FreeRoundslash(SpiritSlash) || Snapshot.Spirit + Epsilon >= HunterRules::Cost(SpiritSlash);
    }
    if (!Blocked()) {
        if (Hammer) {
            Snapshot.ChargeQueued = Buffered == A::Weapon;
            Snapshot.CanChainMovingAttack = Move == 1104 && Resolve(A::Primary) == 1105;
            Snapshot.CanChainSlam = Move >= 1134 && Move < 1140 && Resolve(A::Secondary) == Move + 2;
        } else {
            Snapshot.CanForesight = Resolve(A::Counter) == 147;
            Snapshot.CanSheathe = Resolve(A::Special) == 151;
            Snapshot.DrawReady = Move == 152;
            Snapshot.CanHelmBreaker = Move == 128 && Active && Landed && HunterEffects::Level(S)>0;
            Snapshot.ForesightHasGuard = true; // No Spirit requirement for the parry window.
            // Same cost rule as GA_HunterMove::CanActivateForRequest for 128 (a legacy full gauge converts).
            Snapshot.CanWire = (Snapshot.SpiritLevel > 0 || Snapshot.Spirit >= 100.f) && Resolve(A::Kick) == 128;
        }
    }
    return Snapshot;
}

void GA_HunterStance::Tick(float Dt) {
    if (Visual) Visual->AgeBy(Dt);
    struct FPublish {
        GA_HunterStance& Combat;
        ~FPublish(){ if (auto* Fx=Combat.Effects()) Fx->Publish(); }
    } Publish{*this};
    if (!Ready()) return;
    if (Asc->HasMatchingGameplayTag(TAG_State_Dead) && Player->Hunter.TickGroundDeath(Dt)) return;
    ColorTime=Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout.ColorTime;
    if (!ReceivedInput) {
        FHunterInput::ReleasePointer(this);
        Interrupt();
    }
    if (!Active && NextBasic!=1101 && (ComboGrace-=Dt)<=0) NextBasic=1101;
    ReceivedInput = false;
    if (Player->GetWorld()->GetInputTarget()!=Player) { Interrupt(); return; }
    auto& Pose = Player->Hunter;
    auto& S = *Asc.Get();
    const bool Dead = S.HasMatchingGameplayTag(TAG_State_Dead);
    if (auto* Cuts = Echo(); Cuts && Cuts->IsActive()) {
        if (Dead || S.HasMatchingGameplayTag(TAG_Character_State_Dead)) Cuts->CancelAbility();
        else Cuts->Tick(*this, Dt);
    }
    if (Blocked()) Interrupt();
    // Reserve the last level until the kick resolves.
    if (!(Move==128 && HunterEffects::Level(S)==1) && ColorTime>0 && (ColorTime-=Dt)<=0) {
        HunterEffects::Change(S,0,-1);
        ColorTime = HunterEffects::Level(S)>0 ? LevelSeconds : 0.f;
    }
    auto& Saved=S.GetAttributeSet<UHunterAttributeSet>()->Loadout;
    Saved.ColorTime=ColorTime;
    if (Move==Charging) { Active->ChargeTick(*this, Dt); return; }
    if (Dead || S.HasMatchingGameplayTag(TAG_Character_State_Stunned)) {
        Age = std::min(Age+Dt,Pose.Length());
        Pose.Sample(Age,false);
        return;
    }
    if (Active) {
        Active->Advance(*this, Dt);
        // New contacts already include the remaining substeps of this frame.
        if (auto* Cuts=Echo(); Cuts && Cuts->IsActive()) Cuts->Tick(*this,0.f);
        return;
    }
    auto Velocity = Player->GetCharacterMovement()->GetVelocity();
    constexpr int GraphLocomotion = -2;
    if (Pose.Walk(Hammer, Velocity, Dt, Locomotion != GraphLocomotion)) {
        Locomotion = GraphLocomotion;
        return;
    }
    // Older LocalHunter bundles only contain the individual clips.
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

Core::FString GA_HunterStance::Status() const {
    if (!Ready()) return {};
    auto& S = *Asc.Get();
    if (Hammer) return std::format("Graji HP={:.0f} clip={} charge={} walking={} hit={}",
        S.GetAttributeSet<UHunterAttributeSet>()->GetHealth(),Move%Bank,Move==Charging?ChargeLevel():0,Following,Landed);
    constexpr const char* Colors[]{"None","White","Yellow","Red"};
    auto* Info = Attack(Move);
    const char* Hint = S.HasMatchingGameplayTag(TAG_State_Dead) ? "DEAD" :
        S.HasMatchingGameplayTag(TAG_Character_State_Stunned) ? "HURT" : Move==152 ? "DRAW LMB/MB4 (J/K)" : Move==151 ? "Sheathing" :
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
}
