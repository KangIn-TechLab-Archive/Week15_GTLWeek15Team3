#include "HunterMoveRules.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Core/Math/FRotator.h"
#include "CoreUObject/Reflection/Cast.h"
#include <algorithm>
#include <cmath>

namespace Engine {
using namespace HunterRules;
namespace HunterRules {
    DEFINE_GAMEPLAY_TAG(Yado, "Ability.Hunter.Yado");
    DEFINE_GAMEPLAY_TAG(Busy, "State.Hunter.Busy");
    DEFINE_GAMEPLAY_TAG(Graji,"Ability.Hunter.Graji");
    DEFINE_GAMEPLAY_TAG(SpiritRegen,"State.Yado.SpiritRegen");
    DEFINE_GAMEPLAY_TAG(ParryOpen,"State.Yado.ParryOpen");
    DEFINE_GAMEPLAY_TAG(Empowered,"State.Yado.CounterEmpowered");
    DEFINE_GAMEPLAY_TAG(EvadeOpen,"State.Hunter.EvadeOpen");
    DEFINE_GAMEPLAY_TAG(HeadStrike,"Event.Hunter.Hammer.Head");
    DEFINE_GAMEPLAY_TAG(Buildup,"State.Hunter.Hammer.Buildup");
    DEFINE_GAMEPLAY_TAG(StunEligible,"Combat.Hammer.Stunnable");
    DEFINE_GAMEPLAY_TAG(WireSuperArmor,"State.Hunter.Yado.Wire.SuperArmor");
    DEFINE_GAMEPLAY_TAG(GrajiSuperArmor,"State.Hunter.Graji.SuperArmor");
    DEFINE_GAMEPLAY_TAG(WireCooldown,"Cooldown.Hunter.Yado.Wire");
    const CoreUObject::UClass* SkillFor(int M) {
        if (Dodge(M)) return GA_HunterEvade::StaticClass();
        if (M==101 || M==102 || M==105) return GA_YadoBasic::StaticClass();
        if (M==103) return GA_YadoFadeSlash::StaticClass();
        if (M==104) return GA_YadoThrust::StaticClass();
        if (M>=106 && M<=109) return GA_YadoSpirit::StaticClass();
        if (M==147) return GA_YadoForesight::StaticClass();
        if (M>=151 && M<=155) return GA_YadoDraw::StaticClass();
        if (M==128 || M==138) return GA_YadoWire::StaticClass();
        if (M>=1101 && M<=1103) return GA_Graji::StaticClass();
        if (M==1104 || M==1105) return GA_GrajiSide::StaticClass();
        if (M==1106 || M==1107) return GA_GrajiChargedSwing::StaticClass();
        if (M==1108) return GA_GrajiUppercut::StaticClass();
        if (M==1109) return GA_GrajiChargedSlam::StaticClass();
        if (M==Charging) return GA_GrajiCharge::StaticClass();
        if (M>=1110 && M<=1115) return GA_GrajiSpin::StaticClass();
        if (M>=1134 && M<=1140 && Attack(M)) return GA_GrajiSlam::StaticClass();
        return nullptr;
    }
}
GE_YadoSpiritRegen::GE_YadoSpiritRegen() {
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectMagnitude::Constant(10.f);
    Period=.1f;
    bExecutePeriodicEffectOnApplication=false;
    GrantedTags.AddTag(SpiritRegen);
    Modifiers.push_back({UHunterAttributeSet::GetSpiritAttribute(),EGameplayModOp::AddBase,
        FGameplayEffectMagnitude::Constant(.5f)});
}
void GA_HunterStance::ClearRegen() {
    if (Asc && RegenEffect.IsValid()) Asc->RemoveActiveGameplayEffect(RegenEffect);
    RegenEffect={};
}
GE_YadoWireCooldown::GE_YadoWireCooldown() {
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectMagnitude::Constant(WireCooldownSeconds);
    GrantedTags.AddTag(WireCooldown);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoActive,"Ability.Hunter.Yado.Basic"); }
UBoxComponent* GA_YadoBase::HitBox() const {
    auto* P=CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    return P ? P->Hunter.BladeBox() : nullptr;
}
float GA_YadoBase::Damage(const GA_HunterStance&,float Base) const {
    return Base*(1.f+.1f*HunterEffects::Level(*GetAbilitySystemComponent()));
}
GA_YadoBasic::GA_YadoBasic() {
    AbilityTags.AddTag(Yado);
    AbilityTags.AddTag(YadoActive);
    ActivationOwnedTags.AddTag(YadoActive);
}
FGameplayTag GA_YadoBasic::BladeTag() const { return YadoActive; }
void GA_YadoBase::ActivateAbility(const FGameplayEventData* Request) {
    if (!Request || SkillFor(Request->Variant)!=GetClass() || !HitBox()) { CancelAbility(); return; }
    StartMotion(Request->Variant,*Request);
}
void GA_YadoBasic::FirstHit(GA_HunterStance& C) {
    C.EarnSpirit(25);
}

namespace { DEFINE_GAMEPLAY_TAG(YadoThrustActive,"Ability.Hunter.Yado.Thrust"); }
GA_YadoThrust::GA_YadoThrust() {
    AbilityTags.AddTag(Yado);
    AbilityTags.AddTag(YadoThrustActive);
    ActivationOwnedTags.AddTag(YadoThrustActive);
}
FGameplayTag GA_YadoThrust::BladeTag() const { return YadoThrustActive; }
void GA_YadoThrust::FirstHit(GA_HunterStance& C) { C.EarnSpirit(25); }
namespace { DEFINE_GAMEPLAY_TAG(YadoFadeSlashActive,"Ability.Hunter.Yado.FadeSlash"); }
GA_YadoFadeSlash::GA_YadoFadeSlash() {
    AbilityTags.AddTag(Yado);
    AbilityTags.AddTag(YadoFadeSlashActive);
    ActivationOwnedTags.AddTag(YadoFadeSlashActive);
}
FGameplayTag GA_YadoFadeSlash::BladeTag() const { return YadoFadeSlashActive; }
void GA_YadoFadeSlash::FirstHit(GA_HunterStance& C) { C.EarnSpirit(25); }
namespace { DEFINE_GAMEPLAY_TAG(GrajiActive,"Ability.Hunter.Graji.Basic"); }
FGameplayTag GA_GrajiBase::BladeTag() const { return Graji; }
UBoxComponent* GA_GrajiBase::HitBox() const {
    auto* P=CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    return P ? P->Hunter.HammerBox() : nullptr;
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiSideActive,"Ability.Hunter.Graji.Side"); }
GA_GrajiSide::GA_GrajiSide() {
    AbilityTags.AddTag(Graji);
    AbilityTags.AddTag(GrajiSideActive);
    ActivationOwnedTags.AddTag(GrajiSideActive);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiChargedSwingActive,"Ability.Hunter.Graji.ChargedSwing"); }
GA_GrajiChargedSwing::GA_GrajiChargedSwing() {
    AbilityTags.AddTag(Graji);
    AbilityTags.AddTag(GrajiChargedSwingActive);
    ActivationOwnedTags.AddTag(GrajiChargedSwingActive);
    ActivationOwnedTags.AddTag(GrajiSuperArmor);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiUppercutActive,"Ability.Hunter.Graji.Uppercut"); }
GA_GrajiUppercut::GA_GrajiUppercut() {
    AbilityTags.AddTag(Graji);
    AbilityTags.AddTag(GrajiUppercutActive);
    ActivationOwnedTags.AddTag(GrajiUppercutActive);
    ActivationOwnedTags.AddTag(GrajiSuperArmor);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiChargedSlamActive,"Ability.Hunter.Graji.ChargedSlam"); }
GA_GrajiChargedSlam::GA_GrajiChargedSlam() {
    AbilityTags.AddTag(Graji);
    AbilityTags.AddTag(GrajiChargedSlamActive);
    ActivationOwnedTags.AddTag(GrajiChargedSlamActive);
    ActivationOwnedTags.AddTag(GrajiSuperArmor);
}
GA_Graji::GA_Graji() {
    AbilityTags.AddTag(GrajiActive);
    ActivationOwnedTags.AddTag(GrajiActive);
    AbilityTags.AddTag(Graji);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoSpiritActive,"Ability.Hunter.Yado.Spirit"); }
FGameplayTag GA_YadoSpirit::BladeTag() const { return YadoSpiritActive; }
GA_YadoSpirit::GA_YadoSpirit() {
    AbilityTags.AddTag(YadoSpiritActive);
    ActivationOwnedTags.AddTag(YadoSpiritActive);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoForesightActive,"Ability.Hunter.Yado.Foresight"); }
FGameplayTag GA_YadoForesight::BladeTag() const { return YadoForesightActive; }
GA_YadoForesight::GA_YadoForesight() {
    AbilityTags.AddTag(YadoForesightActive);
    ActivationOwnedTags.AddTag(YadoForesightActive);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoDrawActive,"Ability.Hunter.Yado.Draw"); }
FGameplayTag GA_YadoDraw::BladeTag() const { return YadoDrawActive; }
GA_YadoDraw::GA_YadoDraw() {
    AbilityTags.AddTag(YadoDrawActive);
    ActivationOwnedTags.AddTag(YadoDrawActive);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoWireActive,"Ability.Hunter.Yado.Wire"); }
FGameplayTag GA_YadoWire::BladeTag() const { return YadoWireActive; }
GA_YadoWire::GA_YadoWire() {
    AbilityTags.AddTag(YadoWireActive);
    ActivationOwnedTags.AddTag(YadoWireActive);
    ActivationOwnedTags.AddTag(WireSuperArmor);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiChargeActive,"Ability.Hunter.Graji.Charge"); }
GA_GrajiCharge::GA_GrajiCharge() {
    AbilityTags.AddTag(GrajiChargeActive);
    ActivationOwnedTags.AddTag(GrajiChargeActive);
    ActivationOwnedTags.AddTag(GrajiSuperArmor);
    AbilityTags.AddTag(Graji);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiSpinActive,"Ability.Hunter.Graji.Spin"); }
GA_GrajiSpin::GA_GrajiSpin() {
    AbilityTags.AddTag(GrajiSpinActive);
    ActivationOwnedTags.AddTag(GrajiSpinActive);
    ActivationOwnedTags.AddTag(GrajiSuperArmor);
    AbilityTags.AddTag(Graji);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiSlamActive,"Ability.Hunter.Graji.Slam"); }
GA_GrajiSlam::GA_GrajiSlam() {
    AbilityTags.AddTag(GrajiSlamActive);
    ActivationOwnedTags.AddTag(GrajiSlamActive);
    AbilityTags.AddTag(Graji);
}
namespace { DEFINE_GAMEPLAY_TAG(HunterEvadeActive,"Ability.Hunter.Evade"); }
GA_HunterEvade::GA_HunterEvade() {
    CostGameplayEffectClass = GE_HunterEvadeCost::StaticClass();
    AbilityTags.AddTag(HunterEvadeActive);
    ActivationOwnedTags.AddTag(HunterEvadeActive);
}

GE_IaiParryWindow::GE_IaiParryWindow() {
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectMagnitude::Constant(IaiFrames/60.f);
    GrantedTags.AddTag(ParryOpen);
}
GE_ForesightWindow::GE_ForesightWindow() {
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectMagnitude::Constant(ForesightFrames/60.f);
    GrantedTags.AddTag(ParryOpen);
}
GE_HunterEvadeWindow::GE_HunterEvadeWindow() {
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectMagnitude::Constant(EvadeFrames/60.f);
    GrantedTags.AddTag(EvadeOpen);
}
GE_YadoCounterEmpowered::GE_YadoCounterEmpowered() {
    DurationPolicy=EGameplayEffectDurationType::Infinite;
    GrantedTags.AddTag(Empowered);
}
GE_GrajiBuildup::GE_GrajiBuildup() {
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectMagnitude::Constant(12.f);
    GrantedTags.AddTag(Buildup);
}
void HunterEffects::AddHeadStrike(UAbilitySystemComponent& Source,UAbilitySystemComponent& Target) {
    if (!Target.HasMatchingGameplayTag(StunEligible) ||
        Target.HasMatchingGameplayTag(TAG_Character_State_Stunned)) return;
    Source.ApplyGameplayEffectSpecToTarget(Source.MakeOutgoingSpec(GE_GrajiBuildup::StaticClass()),&Target);
    if (Target.GetTagCount(Buildup)<3) return;
    FGameplayTagContainer Tags;
    Tags.AddTag(Buildup);
    Target.RemoveActiveEffectsWithGrantedTags(Tags);
    Source.ApplyGameplayEffectSpecToTarget(Source.MakeOutgoingSpec(GE_GrajiStun::StaticClass()),&Target);
}
GE_GrajiStun::GE_GrajiStun() {
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectMagnitude::Constant(2.5f);
    GrantedTags.AddTag(TAG_Character_State_Stunned);
    CancelAbilityTags.AddTag(TAG_Character_Ability_Attack);
    BlockAbilityTags.AddTag(TAG_Character_Ability_Attack);
}
GA_HunterMove::GA_HunterMove() {
    ActivationOwnedTags.AddTag(Busy);
    ActivationBlockedTags.AddTag(TAG_State_Dead);
    ActivationBlockedTags.AddTag(TAG_Character_State_Stunned);
    ActivationBlockedTags.AddTag(TAG_Character_State_Dead);
}

EAbilityActivationResult GA_HunterMove::CanActivateForRequest(const FGameplayEventData* Request) const {
    auto R = UGameplayAbility::CanActivateAbility();
    if (R != EAbilityActivationResult::Success) return R;
    auto* P = CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    if (!P || !P->Stance() || !P->Stance()->Ready() || !Request || !Request->Variant || P->Stance()->Blocked())
        return EAbilityActivationResult::Failed;
    int M=Request->Variant;
    if ((M>=Bank)!=P->Stance()->Hammer ||
        SkillFor(M)!=GetClass() || M==138) return EAbilityActivationResult::Failed;
    // A legacy full gauge converts to one level in BeginPhase, after activation.
    if (M==128 && !HunterEffects::Level(*GetAbilitySystemComponent()) &&
        HunterEffects::Spirit(*GetAbilitySystemComponent())<100.f)
        return EAbilityActivationResult::CannotAffordCost;
    if (!Dodge(M) && !P->Stance()->FreeRoundslash(M) && HunterEffects::Spirit(*GetAbilitySystemComponent()) + Epsilon < Cost(Request->Variant))
        return EAbilityActivationResult::CannotAffordCost;
    return R;
}

void GA_HunterMove::ActivateAbility(const FGameplayEventData* Request) {
    StartMotion(Request->Variant,*Request);
}

void GA_HunterMove::StartMotion(int M,const FGameplayEventData& Request) {
    auto& P = *CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    auto& C = *P.Stance();
    // A missing evade clip must not interrupt the previous move or spend stamina.
    if (Dodge(M)) {
        if (!P.Hunter.BeginAbility(*this,M%Bank,C.Hammer)) { CancelAbility(); return; }
        // CancelAbilitiesWithTag runs before ActivateAbility, even when Play fails.
        FGameplayTagContainer Attacks;
        Attacks.AddTag(Yado);
        Attacks.AddTag(Graji);
        GetAbilitySystemComponent()->CancelAbilities(&Attacks,this);
    }
    const bool FromForesight=C.FreeRoundslash(M);
    if (C.Active) C.Active->EndAbility();
    C.Aim = Request.Direction;
    if (!CommitAbility()) { CancelAbility(); return; }
    if (Dodge(M)) ApplyGameplayEffectToOwner(GE_HunterStaminaRegenDelay::StaticClass());
    if (BladeTag().IsValid()) ListenForBlade();
    ContinuePhase(M,FromForesight);
}

void GA_HunterMove::ContinuePhase(int M,bool FromForesight) {
    auto& P = *CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    auto& C = *P.Stance();
    if (!IsActive() || SkillFor(M)!=GetClass() || C.Blocked() ||
        (!Dodge(M) && !FromForesight && HunterEffects::Spirit(*C.Asc.Get())+Epsilon<Cost(M))) return;
    // Evades start only through ActivateAbility, never as a free repeated phase.
    if (Dodge(M) && C.Active==this) return;
    if (!Dodge(M) && !P.Hunter.BeginAbility(*this,M%Bank,C.Hammer)) { CancelAbility(); return; }
    // E 입력 상태가 종료타에서 풀려도 같은 회전의 파티클 크기는 유지
    bHammerWhirlFromE = M >= 1111 && M <= 1115 && (C.Whirlwind || (C.Active == this && bHammerWhirlFromE));
    CloseHitWindow();
    if (C.Active==this) C.Finish(false); // Reset the phase, keep the ASC activation and cooldown.
    if (M==Charging) { static_cast<GA_GrajiCharge*>(this)->Elapsed=0; C.ChargePose=116; }
    if (M==1110) C.Turns=0;
    if (M==1111) C.Turns=std::min(3,C.Turns+1);
    if (M!=1111) C.Whirlwind=false;
    P.GetCharacterMovement()->StopMovementImmediately();
    if (C.Aim.LengthSquared() > .01f && (!Dodge(M) || M==1010) && M != 152 && M != 153) {
        auto T = P.GetActorTransform();
        T.mRotation = FQuat{FRotator{0, std::atan2(C.Aim.y,C.Aim.x)*57.2957795f, 0}};
        P.SetActorTransform(T);
    }
    if (M<1101 || M>1103) { C.RepeatBasic=false; C.QueuedSwings=0; }
    C.NextBasic = M==1101 || M==1102 ? M+1 : M==1105 ? 1102 : 1101;
    C.ComboGrace = .65f;
    C.Move = M;
    C.Active = this;
    C.EndHold = C.Age = 0;
    C.Locomotion = 0;
    C.Rate = M == 151 ? P.Hunter.Length() / Entry[C.Quick] : C.Hammer && Attack(M) ? 1.35f : 1.f;
    C.Landed = false;
    Windows = {};
    DelayedHits.reset();
    Strike = -1;
    Victims.clear();
    ForesightRoundslash=FromForesight;
    if (C.Hammer && Attack(M)) PrepareHammerWindows(M,*P.Hunter.Sequence());
    else HammerKeys.clear();
    for (const auto& Key : HammerKeys.empty()?P.Hunter.Sequence()->GetNotifies():HammerKeys)
        if (Key.mName=="Hunter.HitWindow" && Key.mDuration>0) P.Hunter.LimitBlend(Key.mTime);
    BeginPhase(C,M);
    P.Hunter.Sample(0,false);
}

void GA_HunterMove::BeginPhase(GA_HunterStance& C,int M) {
    auto& S=*GetAbilitySystemComponent();
    if (Dodge(M)) C.DefenseWindow=S.ApplyGameplayEffectSpecToSelf(S.MakeOutgoingSpec(GE_HunterEvadeWindow::StaticClass()));
    else HunterEffects::Change(S,-Cost(M));
}
void GA_YadoSpirit::BeginPhase(GA_HunterStance&,int M) {
    if (!ForesightRoundslash) HunterEffects::Change(*GetAbilitySystemComponent(),-Cost(M));
}
void GA_YadoForesight::BeginPhase(GA_HunterStance& C,int) {
    auto& S=*GetAbilitySystemComponent();
    // Save the starting body bounds before the backstep moves the player.
    auto* Capsule=C.Player->GetCapsuleComponent();
    C.ForesightOrigin=Capsule->GetTransform().mLocation;
    C.ForesightRadius=Capsule->GetScaledCapsuleRadius().GetBase();
    C.ForesightHalfHeight=Capsule->GetScaledCapsuleHalfHeight().GetBase();
    C.DefenseWindow=S.ApplyGameplayEffectSpecToSelf(S.MakeOutgoingSpec(GE_ForesightWindow::StaticClass()));
}
void GA_YadoDraw::BeginPhase(GA_HunterStance& C,int M) {
    auto& S=*GetAbilitySystemComponent();
    if (M==155) {
        C.DefenseWindow=S.ApplyGameplayEffectSpecToSelf(S.MakeOutgoingSpec(GE_IaiParryWindow::StaticClass()));
        HunterEffects::Cue(S,"Hunter.IaiDraw",C.Player->GetActorLocation());
    }
}
void GA_YadoWire::BeginPhase(GA_HunterStance& C,int M) {
    // Recover an unconverted full gauge from older sessions before checking the follow-up.
    auto& S=*GetAbilitySystemComponent();
    if (M==128 && !HunterEffects::Level(S) && HunterEffects::Spirit(S)>=100.f)
        C.EarnSpirit(0.f);
    if (M==138 && C.Player->Hunter.KickTarget() && HunterEffects::Level(S)>0) {
        HunterEffects::Change(S,0,-1);
        DelayedHits=std::make_shared<FDelayedBladeHits>(FDelayedBladeHits{138,6,.40f,.10f,0.f});
        C.Player->Hunter.AimPlunge();
        HunterEffects::Cue(S,"Hunter.SpiritSwing",C.Player->GetActorLocation());
    }
}

void GA_HunterMove::OnEndAbility(bool Cancelled) {
    CloseHitWindow();
    Victims.clear();
    if (auto* P = CoreUObject::Cast<ATestCharacter>(GetAvatarActor()); P && P->Stance() && P->Stance()->Active == this)
        P->Stance()->Finish(Cancelled);
}

float GA_HunterMove::Damage(const GA_HunterStance&,float Base) const { return Base; }
void GA_HunterMove::FirstHit(GA_HunterStance&) {}
void GA_YadoSpirit::FirstHit(GA_HunterStance& C) {
    if(C.Move==109 && !ForesightRoundslash) C.Upgrade();
}
void GA_YadoForesight::OnCounter(GA_HunterStance& C) {
    C.EarnSpirit(100);
}
float GA_YadoDraw::Damage(const GA_HunterStance& C,float Base) const {
    return GA_YadoBase::Damage(C,C.Move==155 && C.Countered()?42.f:Base);
}
int GA_YadoDraw::FollowUp(const GA_HunterStance& C) const {
    return C.Move==151?152:C.Move==152?153:0;
}
void GA_YadoWire::FirstHit(GA_HunterStance& C) {
    if (C.Move==128) C.Player->Hunter.BeginKickLift();
}
void GA_YadoWire::OnEndAbility(bool Cancelled) {
    if (auto* P=CoreUObject::Cast<ATestCharacter>(GetAvatarActor())) P->Hunter.EndKickLift();
    GA_HunterMove::OnEndAbility(Cancelled);
}
int GA_YadoWire::FollowUp(const GA_HunterStance& C) const {
    return C.Move==128 ? 138 : 0;
}
UBoxComponent* GA_YadoWire::HitBox() const {
    auto* P=CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    if(P && P->Stance() && P->Stance()->Move==128) return P->Hunter.KickBox();
    return GA_YadoBase::HitBox();
}
void GA_YadoDraw::FirstHit(GA_HunterStance& C) {
    if (C.Move==154) {
        C.ClearRegen();
        C.EarnSpirit(50.f);
    }
}
int GA_HunterMove::ReleaseCharge(const GA_HunterStance& C,bool Moving) const {
    int Stage=C.ChargeLevel();
    return Stage==1 ? 1106 : Stage==2 ? 1108 : Moving ? 1110 : 1109;
}
int GA_HunterMove::FollowUp(const GA_HunterStance& C) const {
    switch (C.Move) {
    case 1110: case 1111:
        return (C.Whirlwind ? C.SpinHeld : C.Turns<3) ? 1111 : 1112;
    default: return 0;
    }
}

}
