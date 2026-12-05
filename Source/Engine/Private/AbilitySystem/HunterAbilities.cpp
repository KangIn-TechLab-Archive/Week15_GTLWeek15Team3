#include "HunterMoveRules.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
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
    DEFINE_GAMEPLAY_TAG(WireCooldown,"Cooldown.Hunter.Yado.Wire");
    const CoreUObject::UClass* SkillFor(int M) {
        if (Dodge(M)) return GA_HunterEvade::StaticClass();
        if (M>=101 && M<=105) return GA_Yado::StaticClass();
        if (M>=106 && M<=109) return GA_YadoSpirit::StaticClass();
        if (M==147) return GA_YadoForesight::StaticClass();
        if (M>=151 && M<=155) return GA_YadoDraw::StaticClass();
        if (M==128 || M==136 || M==138) return GA_YadoWire::StaticClass();
        if (M>=1101 && M<=1105) return GA_Graji::StaticClass();
        if (M==Charging || (M>=1106 && M<=1109)) return GA_GrajiCharge::StaticClass();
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
GA_Yado::GA_Yado() {
    AbilityTags.AddTag(YadoActive);
    ActivationOwnedTags.AddTag(YadoActive);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiActive,"Ability.Hunter.Graji.Basic"); }
GA_Graji::GA_Graji() {
    AbilityTags.AddTag(GrajiActive);
    ActivationOwnedTags.AddTag(GrajiActive);
    AbilityTags.AddTag(Graji);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoSpiritActive,"Ability.Hunter.Yado.Spirit"); }
GA_YadoSpirit::GA_YadoSpirit() {
    AbilityTags.AddTag(YadoSpiritActive);
    ActivationOwnedTags.AddTag(YadoSpiritActive);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoForesightActive,"Ability.Hunter.Yado.Foresight"); }
GA_YadoForesight::GA_YadoForesight() {
    AbilityTags.AddTag(YadoForesightActive);
    ActivationOwnedTags.AddTag(YadoForesightActive);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoDrawActive,"Ability.Hunter.Yado.Draw"); }
GA_YadoDraw::GA_YadoDraw() {
    AbilityTags.AddTag(YadoDrawActive);
    ActivationOwnedTags.AddTag(YadoDrawActive);
    AbilityTags.AddTag(Yado);
}
namespace { DEFINE_GAMEPLAY_TAG(YadoWireActive,"Ability.Hunter.Yado.Wire"); }
GA_YadoWire::GA_YadoWire() {
    AbilityTags.AddTag(YadoWireActive);
    ActivationOwnedTags.AddTag(YadoWireActive);
    AbilityTags.AddTag(Yado);
    CooldownGameplayEffectClass=GE_YadoWireCooldown::StaticClass();
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiChargeActive,"Ability.Hunter.Graji.Charge"); }
GA_GrajiCharge::GA_GrajiCharge() {
    AbilityTags.AddTag(GrajiChargeActive);
    ActivationOwnedTags.AddTag(GrajiChargeActive);
    AbilityTags.AddTag(Graji);
}
namespace { DEFINE_GAMEPLAY_TAG(GrajiSpinActive,"Ability.Hunter.Graji.Spin"); }
GA_GrajiSpin::GA_GrajiSpin() {
    AbilityTags.AddTag(GrajiSpinActive);
    ActivationOwnedTags.AddTag(GrajiSpinActive);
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
    CancelAbilitiesWithTag.AddTag(Yado);
    CancelAbilitiesWithTag.AddTag(Graji);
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
        SkillFor(M)!=GetClass() || M==136 || M==138) return EAbilityActivationResult::Failed;
    if (!Dodge(M) && HunterEffects::Spirit(*GetAbilitySystemComponent()) + Epsilon < Cost(Request->Variant))
        return EAbilityActivationResult::CannotAffordCost;
    return R;
}

void GA_HunterMove::ActivateAbility(const FGameplayEventData* Request) {
    auto& P = *CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    auto& C = *P.Stance();
    const int M = Request->Variant;
    // A missing evade clip must not interrupt the previous move or spend stamina.
    if (Dodge(M) && !P.Hunter.Play(M%Bank,C.Hammer)) { CancelAbility(); return; }
    if (C.Active) C.Active->EndAbility();
    C.Aim = Request->Direction;
    if (!CommitAbility()) { CancelAbility(); return; }
    if (Dodge(M)) ApplyGameplayEffectToOwner(GE_HunterStaminaRegenDelay::StaticClass());
    ContinuePhase(M);
}

void GA_HunterMove::ContinuePhase(int M) {
    auto& P = *CoreUObject::Cast<ATestCharacter>(GetAvatarActor());
    auto& C = *P.Stance();
    if (!IsActive() || SkillFor(M)!=GetClass() || C.Blocked() ||
        (!Dodge(M) && HunterEffects::Spirit(*C.Asc.Get())+Epsilon<Cost(M)) ||
        (M==136 && (C.Move!=128 || !C.Landed || !HunterEffects::Level(*C.Asc.Get())))) return;
    // Evades start only through ActivateAbility, never as a free repeated phase.
    if (Dodge(M) && C.Active==this) return;
    if (!Dodge(M) && !P.Hunter.Play(M%Bank,C.Hammer)) { CancelAbility(); return; }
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
    auto& ASC = *GetAbilitySystemComponent();
    if (M==136) HunterEffects::Change(ASC,0,-1);
    const float Gauge = HunterEffects::Spirit(ASC);
    auto* Window = M==155 ? GE_IaiParryWindow::StaticClass() :
        M==147 && Gauge>Epsilon ? GE_ForesightWindow::StaticClass() :
        Dodge(M) ? GE_HunterEvadeWindow::StaticClass() : nullptr;
    if (Window) C.DefenseWindow=ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(Window));
    C.Landed = false;
    Strike = -1;
    Victims.clear();
    if (!Dodge(M)) HunterEffects::Change(ASC, M == 147 ? -Gauge : -Cost(M));
    P.Hunter.Sample(0,false);
    C.Log("begin");
}

void GA_HunterMove::OnEndAbility(bool Cancelled) {
    Victims.clear();
    if (auto* P = CoreUObject::Cast<ATestCharacter>(GetAvatarActor()); P && P->Stance() && P->Stance()->Active == this)
        P->Stance()->Finish(Cancelled);
}

float GA_HunterMove::Damage(const GA_HunterStance& C,float Base) const {
    if (C.Hammer) return Base;
    if (C.Move==155 && C.Countered()) Base=42.f;
    return Base*(1.f+.1f*HunterEffects::Level(*C.Asc.Get()));
}
void GA_HunterMove::FirstHit(GA_HunterStance& C) {
    auto& S=*C.Asc.Get();
    if (C.Move>=101 && C.Move<=105) HunterEffects::Change(S,25);
    if (C.Move==147 && C.Countered()) HunterEffects::Change(S,100);
    if (C.Move==155 && C.Countered()) HunterEffects::Change(S,30);
    if (C.Move==109) C.Upgrade();
    if (C.Move==154) {
        C.ClearRegen();
        C.RegenEffect=S.ApplyGameplayEffectSpecToSelf(S.MakeOutgoingSpec(GE_YadoSpiritRegen::StaticClass()));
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
    case 128: case 136: return 138;
    case 151: return 152;
    case 152: return 153;
    default: return 0;
    }
}

}
