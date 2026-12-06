#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/HunterSound.h"
#include "HunterMoveRules.h"
#include "Engine/APawn.h"
#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"

#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/Component/UDecalComponent.h"
#include "Engine/Component/UOssuaryWraithBrainComponent.h"
#include "Engine/HunterPose.h"
#include "Engine/HunterVfx.h"
#include "Engine/ATestCharacter.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/UWorld.h"
#include "Core/Log/Log.h"
#include "PhysicsRuntime/FBodyInstance.h"
#include "PhysicsRuntime/FPhysicsScene.h"

#include "Engine/AbilitySystem/GameplayTags.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Engine {
    namespace {
        DEFINE_GAMEPLAY_TAG(RegenBlocked, "State.Hunter.StaminaRegenBlocked");
        DEFINE_GAMEPLAY_TAG(RegenInstalled, "State.Hunter.StaminaRegen");
        DEFINE_GAMEPLAY_TAG(HitProtectionDisabled, "State.Hunter.HitProtectionDisabled");
        DEFINE_LOG_CATEGORY_STATIC(LogHunterCue, Log, All);
        DEFINE_GAMEPLAY_TAG(SpiritDelta, "Data.Hunter.Spirit");
        DEFINE_GAMEPLAY_TAG(SpiritLevelDelta, "Data.Hunter.SpiritLevel");
        DEFINE_GAMEPLAY_TAG(FlaskHealing, "Data.Hunter.FlaskHealing");
        DEFINE_GAMEPLAY_TAG(SwingTag, "GameplayCue.Hunter.Swing");
        DEFINE_GAMEPLAY_TAG(SpiritSwingTag, "GameplayCue.Hunter.SpiritSwing");
        DEFINE_GAMEPLAY_TAG(IaiDrawTag, "GameplayCue.Hunter.IaiDraw");
        DEFINE_GAMEPLAY_TAG(IaiCutTag, "GameplayCue.Hunter.IaiCut");
        DEFINE_GAMEPLAY_TAG(IaiConfirmTag, "GameplayCue.Hunter.IaiConfirm");
        DEFINE_GAMEPLAY_TAG(SheatheTag, "GameplayCue.Hunter.Sheathe");
        DEFINE_GAMEPLAY_TAG(ContactTag, "GameplayCue.Hunter.Contact");
        DEFINE_GAMEPLAY_TAG(HammerSweepTag, "GameplayCue.Hunter.Hammer.Sweep");
        DEFINE_GAMEPLAY_TAG(HammerWhirlTag, "GameplayCue.Hunter.Hammer.Whirl");
        DEFINE_GAMEPLAY_TAG(HammerGroundShockTag, "GameplayCue.Hunter.Hammer.GroundShock");
        constexpr Int32 ExpandedHammerWhirl = 1;
        DEFINE_GAMEPLAY_TAG(KindredImpactCue, "GameplayCue.Kindred.Impact");
        DEFINE_GAMEPLAY_TAG(ForesightCue, "GameplayCue.Hunter.ForesightSuccess");
        DEFINE_GAMEPLAY_TAG(CounterTag, "GameplayCue.Hunter.Counter");
        DEFINE_GAMEPLAY_TAG(GlintTag, "GameplayCue.Hunter.Glint");
        DEFINE_GAMEPLAY_TAG(IaiCrossTag, "GameplayCue.Hunter.IaiCross");
        // Hit protection ends with the hit reaction, including under super armor.
        constexpr float HitReactionSeconds = .45f;
    }

    void UHunterAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& Value) const {
        UCharacterBaseAttributeSet::PreAttributeBaseChange(Attribute, Value);
        if (Attribute == GetMaxStaminaAttribute()) Value = std::max(0.f, Value);
        if (Attribute == GetStaminaAttribute()) Value = std::clamp(Value, 0.f, GetMaxStamina());
        if (Attribute == GetSpiritAttribute()) Value = std::clamp(Value, 0.f, 100.f);
        if (Attribute == GetSpiritLevelAttribute()) Value = std::round(std::clamp(Value, 0.f, 3.f));
        if (Attribute == GetMaxFlaskChargesAttribute()) Value = std::max(0.f, std::floor(Value));
        if (Attribute == GetFlaskChargesAttribute()) Value = std::clamp(std::floor(Value), 0.f, GetMaxFlaskCharges());
    }

    void UHunterAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& Value) {
        PreAttributeBaseChange(Attribute, Value);
    }

    void UHunterAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float, float Value) {
        if (Attribute == GetMaxFlaskChargesAttribute() && GetFlaskCharges() > Value) {
            SetFlaskCharges(Value);
        }
    }

    void UHunterAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) {
        if (Data.EvaluatedAttribute == GetHealthAttribute() &&
            Data.EffectSpec.Def->IsA(GE_HunterRevive::StaticClass()) && GetHealth() > 0.f) {
            const auto Handle = DeadHandle;
            DeadHandle = {};
            Data.Target.RemoveActiveGameplayEffect(Handle);
            return;
        }
        if (Data.EvaluatedAttribute != GetDamageAttribute() || GetDamage() <= 0.f) {
            UCharacterBaseAttributeSet::PostGameplayEffectExecute(Data);
            return;
        }
        ATestCharacter* Pawn = CoreUObject::Cast<ATestCharacter>(Data.Target.GetAvatarActor());
        // Consume before dispatching defense effects: their callbacks may deal damage too.
        const float Incoming = GetDamage();
        InitDamage(0.f);
        // Other effects writing Damage may omit the common GE's application requirement.
        if (ResolvingDamage || Data.Target.HasMatchingGameplayTag(TAG_State_Dead) ||
            Data.Target.HasMatchingGameplayTag(TAG_Hunter_HitProtected)) return;
        // Defense and health callbacks can submit another hit before protection starts.
        ResolvingDamage = true;
        if (Pawn && !Pawn->IsGrabbed() && Pawn->Stance() && Pawn->Stance()->TryDefend()) {
            ResolvingDamage = false;
            return;
        }
        InitDamage(Incoming);
        const float Before = GetHealth();
        UCharacterBaseAttributeSet::PostGameplayEffectExecute(Data);
        // 방어 판정을 통과해 실제로 잃은 체력만 사용. 치명타도 생존자용 피격 무적·경직과 별개로 명중음 실행
        const float AppliedDamage = Before - GetHealth();
        const auto* Instigator = Data.EffectSpec.Instigator.Get();
        if (Data.Target.IsPlaying() && AppliedDamage > 0.f &&
            Data.EffectSpec.Def->GetClass() == GE_CharacterBase_DecreaseHealth::StaticClass() &&
            Instigator && Instigator->GetComponentByClass<UOssuaryWraithBrainComponent>()) {
            FGameplayCueParameters Parameters{};
            Parameters.RawMagnitude = AppliedDamage;
            Parameters.Instigator = Data.EffectSpec.Instigator;
            Parameters.EffectCauser = Data.EffectSpec.EffectCauser;
            Data.Target.ExecuteGameplayCue(KindredImpactCue, Parameters);
        }
        if (Data.Target.IsPlaying() && GetHealth() < Before && GetHealth() > 0.f &&
            !Data.Target.HasMatchingGameplayTag(TAG_State_Dead)) {
            Data.Target.ApplyGameplayEffectSpecToSelf(
                Data.Target.MakeOutgoingSpec(GE_HunterHitProtection::StaticClass()));
            if (Data.Target.IsPlaying() && !Data.Target.HasMatchingGameplayTag(TAG_State_Dead) && (!Pawn || (Data.Target.GetAvatarActor() == Pawn && !Pawn->IsGrabbed()))) {
                // 무적 없이 경직 중 다시 맞으면 경직을 새로 걸어 피격 모션을 처음부터 재생
                if (Data.Target.HasMatchingGameplayTag(TAG_Character_State_Stunned)) {
                    FGameplayTagContainer Stunned;
                    Stunned.AddTag(TAG_Character_State_Stunned);
                    Data.Target.RemoveActiveEffectsWithGrantedTags(Stunned);
                }
                Data.Target.ApplyGameplayEffectSpecToSelf(
                    Data.Target.MakeOutgoingSpec(GE_HunterHitStun::StaticClass()));
            }
        }
        ResolvingDamage = false;
    }

    GE_HunterDead::GE_HunterDead() {
        DurationPolicy = EGameplayEffectDurationType::Infinite;
        ApplicationTagRequirements.IgnoreTags.AddTag(TAG_State_Dead);
        GrantedTags.AddTag(TAG_State_Dead);
    }

    bool UHunterAttributeSet::ApplyDeathState(UAbilitySystemComponent& ASC) {
        if (ASC.GetAttributeSet<UHunterAttributeSet>() != this || !ASC.IsPlaying()) return false;
        if (ASC.HasMatchingGameplayTag(TAG_State_Dead)) return DeadHandle.IsValid();
        DeadHandle = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(GE_HunterDead::StaticClass()));
        return DeadHandle.IsValid();
    }

    GE_HunterRevive::GE_HunterRevive() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        ApplicationTagRequirements.RequireTags.AddTag(TAG_State_Dead);
        Modifiers.push_back({UHunterAttributeSet::GetHealthAttribute(), EGameplayModOp::Override,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Data_MaxHealth)});
    }

    GE_HunterHitStun::GE_HunterHitStun() {
        ApplicationTagRequirements.IgnoreTags.AddTag(HunterRules::WireSuperArmor);
        ApplicationTagRequirements.IgnoreTags.AddTag(HunterRules::GrajiSuperArmor);
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(HitReactionSeconds);
        GrantedTags.AddTag(TAG_Character_State_Stunned);
    }

    GE_HunterHitProtection::GE_HunterHitProtection() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(HitReactionSeconds);
        ApplicationTagRequirements.IgnoreTags.AddTag(HitProtectionDisabled);
        GrantedTags.AddTag(TAG_Hunter_HitProtected);
    }

    GE_YadoCounterProtection::GE_YadoCounterProtection() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        // 155 반격 후속타 지연(FDelayedBladeHits Delay 1초)과 같은 길이
        DurationMagnitude = FGameplayEffectMagnitude::Constant(1.f);
        GrantedTags.AddTag(TAG_Hunter_HitProtected);
    }

    GE_YadoForesightSuccess::GE_YadoForesightSuccess() {
        DurationPolicy=EGameplayEffectDurationType::Instant;
        GameplayCues.push_back(ForesightCue);
    }
    GC_YadoForesightSuccess::GC_YadoForesightSuccess() {
        GameplayCueTag=ForesightCue;
    }

    GE_HunterBladeContact::GE_HunterBladeContact() {
        DurationPolicy=EGameplayEffectDurationType::Instant;
        GameplayCues.push_back(ContactTag);
    }

    GE_HunterEvadeCost::GE_HunterEvadeCost() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        Modifiers.push_back({UHunterAttributeSet::GetStaminaAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(-30.f)});
    }

    GE_HunterHealingFlask::GE_HunterHealingFlask() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        // A lethal hit from a charge-change listener must never be followed by healing.
        Modifiers.push_back({UCharacterBaseAttributeSet::GetHealthAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(FlaskHealing)});
        Modifiers.push_back({UHunterAttributeSet::GetFlaskChargesAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(-1.f)});
    }

    GE_HunterStaminaRegenDelay::GE_HunterStaminaRegenDelay() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(1.f);
        StackingType = EGameplayEffectStackingType::AggregateByTarget;
        StackLimitCount = 1;
        GrantedTags.AddTag(RegenBlocked);
    }

    GE_HunterStaminaRegen::GE_HunterStaminaRegen() {
        DurationPolicy = EGameplayEffectDurationType::Infinite;
        Period = .1f;
        bExecutePeriodicEffectOnApplication = false;
        StackingType = EGameplayEffectStackingType::AggregateByTarget;
        StackLimitCount = 1;
        GrantedTags.AddTag(RegenInstalled);
        Execution = UHunterStaminaExecution::StaticClass();
    }

    void UHunterStaminaExecution::Execute(const FGameplayEffectSpec&, UAbilitySystemComponent*,
                                            UAbilitySystemComponent& Target, FOutput& Out) const {
        const auto* Stats = Target.GetAttributeSet<UHunterAttributeSet>();
        if (!Stats || Target.HasMatchingGameplayTag(RegenBlocked) ||
            Target.HasMatchingGameplayTag(TAG_State_Dead) || Target.HasMatchingGameplayTag(TAG_Character_State_Dead)) return;
        const float Gain = std::min(2.f, Stats->GetMaxStamina() - Stats->GetStamina());
        if (Gain > 0.f) Out.Modifiers.push_back({UHunterAttributeSet::GetStaminaAttribute(),
            EGameplayModOp::AddBase, FGameplayEffectMagnitude::Constant(Gain)});
    }

    GE_HunterSpirit::GE_HunterSpirit() {
        Modifiers.push_back({UHunterAttributeSet::GetSpiritAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(SpiritDelta)});
        Modifiers.push_back({UHunterAttributeSet::GetSpiritLevelAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(SpiritLevelDelta)});
    }

    GC_HunterSwing::GC_HunterSwing() {
        GameplayCueTag = SwingTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "701037100.masset";
    }

    GC_HunterSpiritSwing::GC_HunterSpiritSwing() {
        GameplayCueTag = SpiritSwingTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "428524109.masset";
    }

    GC_YadoIaiDraw::GC_YadoIaiDraw() {
        GameplayCueTag = IaiDrawTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "1030101520.masset";
    }

    GC_YadoIaiConfirm::GC_YadoIaiConfirm() {
        GameplayCueTag = IaiConfirmTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder()+"YadoParry65G60.masset";
    }

    GC_YadoIaiCut::GC_YadoIaiCut() {
        GameplayCueTag = IaiCutTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "183071894.masset";
    }

    GC_HunterSheathe::GC_HunterSheathe() {
        GameplayCueTag = SheatheTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "145204752.masset";
    }

    constexpr char HunterContactSoundFile[] = "121212951.wav";
    constexpr char KindredImpactSoundFile[] = "Temple/Audio/KindredImpact.wav";

    GC_HunterContact::GC_HunterContact() {
        GameplayCueTag = ContactTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + HunterContactSoundFile;
        BurstEffects.ParticleTemplatePath = FHunterPose::AssetFolder() + "P_Contact.masset";
    }

    GC_KindredImpact::GC_KindredImpact() {
        GameplayCueTag = KindredImpactCue;
        BurstEffects.SoundPath = KindredImpactSoundFile;
    }

    GC_HunterHammerSweep::GC_HunterHammerSweep() {
        GameplayCueTag = HammerSweepTag;
        BurstEffects.ParticleTemplatePath = "Particles/Hammer/PS_HammerSweep.masset";
    }

    GC_HunterHammerWhirl::GC_HunterHammerWhirl() {
        GameplayCueTag = HammerWhirlTag;
        BurstEffects.ParticleTemplatePath = "Particles/Hammer/PS_HammerWhirl.masset";
        BurstEffects.bAttachToTarget = true;
    }

    void GC_HunterHammerWhirl::OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const {
        auto* Manager = Target.GetWorld()->GetSubsystem<UGameplayCueManager>();
        auto* Wind = Manager ? Manager->PlayBurst(BurstEffects, Target, Parameters) : nullptr;
        if (Wind && Parameters.Variant == ExpandedHammerWhirl) {
            // E 회전만 첫 파티클 틱 전에 가로 반경 14%, 세로 두께 20% 확대
            FTransform Transform = Wind->GetActorTransform();
            Transform.mScale = {1.14f, 1.14f, 1.20f};
            Wind->SetActorTransform(Transform);
        }
    }

    GC_HunterHammerGroundShock::GC_HunterHammerGroundShock() {
        GameplayCueTag = HammerGroundShockTag;
        BurstEffects.ParticleTemplatePath = "Particles/Hammer/PS_HammerGroundShock.masset";
    }

    void GC_HunterHammerGroundShock::OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const {
        auto* Manager = Target.GetWorld()->GetSubsystem<UGameplayCueManager>();
        auto* Impact = Manager ? Manager->PlayBurst(BurstEffects, Target, Parameters) : nullptr;
        if (!Impact) {
            return;
        }

        // 데칼의 투영 깊이는 로컬 X. 파티클의 지면 법선 방향에 X를 맞추고 같은 액터에 수명 귀속
        auto Decal = CoreUObject::NewObject<UDecalComponent>();
        Decal->SetName("HammerImpactNormal");
        Decal->SetExtent({.16f, 1.12f, 1.12f});
        Decal->SetOpacity(.82f);
        Decal->SetNormalStrength(1.2f);
        Decal->SetNormalMapPath("Particles/Hammer/T_HammerImpactNormal.masset");
        const FQuat Projection{FRotator{90.f, 0.f, 0.f}};
        Decal->SetTransform(FTransform{Parameters.Location, Parameters.Rotation * Projection, {1.f, 1.f, 1.f}});
        Impact->AddComponent(std::move(Decal));
    }

    GC_HunterCounter::GC_HunterCounter() {
        GameplayCueTag = CounterTag;
        BurstEffects.ParticleTemplatePath = FHunterPose::AssetFolder() + "P_Counter.masset";
    }

    GC_YadoIaiCross::GC_YadoIaiCross() {
        GameplayCueTag = IaiCrossTag;
    }

    GC_HunterGlint::GC_HunterGlint() {
        GameplayCueTag = GlintTag;
        BurstEffects.ParticleTemplatePath = FHunterPose::AssetFolder() + "P_Glint.masset";
    }

    namespace HunterEffects {
        void DisableHitProtection(UAbilitySystemComponent& ASC) {
            if (!ASC.HasMatchingGameplayTag(HitProtectionDisabled)) ASC.AddLooseGameplayTag(HitProtectionDisabled);
        }

        bool TryRevive(UAbilitySystemComponent& ASC) {
            const auto* Stats = ASC.GetAttributeSet<UHunterAttributeSet>();
            if (!Stats || !Stats->DeathEffect().IsValid() || !ASC.IsPlaying() || !ASC.HasMatchingGameplayTag(TAG_State_Dead) ||
                Stats->GetMaxHealth() <= 0.f) return false;
            auto Spec = ASC.MakeOutgoingSpec(GE_HunterRevive::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Data_MaxHealth, Stats->GetMaxHealth());
            bool Applied = false;
            ASC.ApplyGameplayEffectSpecToSelf(Spec, &Applied);
            return Applied && !ASC.HasMatchingGameplayTag(TAG_State_Dead);
        }

        bool TryUseHealingFlask(UAbilitySystemComponent& ASC) {
            auto* Stats = ASC.GetAttributeSet<UHunterAttributeSet>();
            if (!Stats || Stats->UsingFlask || Stats->ResolvingDamage ||
                !ASC.IsPlaying() || Stats->GetFlaskCharges() < 1.f || Stats->GetHealth() <= 0.f ||
                Stats->GetHealth() >= Stats->GetMaxHealth() || ASC.HasMatchingGameplayTag(TAG_State_Dead) ||
                ASC.HasMatchingGameplayTag(TAG_Character_State_Dead)) {
                return false;
            }
            constexpr float HealingFraction = .30f;
            auto Spec = ASC.MakeOutgoingSpec(GE_HunterHealingFlask::StaticClass());
            Spec.SetSetByCallerMagnitude(FlaskHealing, Stats->GetMaxHealth() * HealingFraction);
            bool Applied = false;
            Stats->UsingFlask = true;
            ASC.ApplyGameplayEffectSpecToSelf(Spec, &Applied);
            Stats->UsingFlask = false;
            return Applied;
        }

        bool Init(UAbilitySystemComponent& ASC) {
            auto* World = ASC.GetWorld();
            auto* Manager = World->GetSubsystem<UGameplayCueManager>();
            if (!Manager) return false;
            Manager->RegisterBurst(GC_HunterSwing::StaticClass());
            Manager->RegisterBurst(GC_HunterSpiritSwing::StaticClass());
            Manager->RegisterBurst(GC_YadoIaiDraw::StaticClass());
            Manager->RegisterBurst(GC_YadoIaiCut::StaticClass());
            Manager->RegisterBurst(GC_YadoIaiConfirm::StaticClass());
            Manager->RegisterBurst(GC_HunterSheathe::StaticClass());
            Manager->RegisterBurst(GC_HunterContact::StaticClass());
            Manager->RegisterBurst(GC_HunterHammerSweep::StaticClass());
            Manager->RegisterBurst(GC_HunterHammerWhirl::StaticClass());
            Manager->RegisterBurst(GC_HunterHammerGroundShock::StaticClass());
            Manager->RegisterBurst(GC_KindredImpact::StaticClass());
            Manager->RegisterBurst(GC_YadoForesightSuccess::StaticClass());
            // 해머와 권속의 명중음을 월드 캐시에 준비해 첫 명중 프레임의 파일 열기 방지
            // 재빙의 시 캐시 재사용. 오디오 준비 실패와 무관한 전투 초기화
            if (auto* Audio = World->GetSubsystem<UAudioSubsystem>()) {
                Audio->PreloadSound(FHunterPose::AssetFolder() + HunterContactSoundFile);
                Audio->PreloadSound(KindredImpactSoundFile);
            }
            Manager->RegisterBurst(GC_HunterCounter::StaticClass());
            Manager->RegisterBurst(GC_HunterGlint::StaticClass());
            Manager->RegisterBurst(GC_YadoIaiCross::StaticClass());
            Manager->RegisterBurst(GC_HunterSound::StaticClass());
            if (!ASC.InitAttributeSet<UHunterAttributeSet>()) return false;
            return ASC.HasMatchingGameplayTag(RegenInstalled) ||
                ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(GE_HunterStaminaRegen::StaticClass())).IsValid();
        }

        float Spirit(const UAbilitySystemComponent& ASC) {
            return ASC.GetNumericAttribute(UHunterAttributeSet::GetSpiritAttribute());
        }

        int Level(const UAbilitySystemComponent& ASC) {
            return static_cast<int>(ASC.GetNumericAttribute(UHunterAttributeSet::GetSpiritLevelAttribute()));
        }

        void Change(UAbilitySystemComponent& ASC, float GaugeDelta, int LevelDelta) {
            if (GaugeDelta == 0.f && LevelDelta == 0) return;
            auto Spec = ASC.MakeOutgoingSpec(GE_HunterSpirit::StaticClass());
            Spec.SetSetByCallerMagnitude(SpiritDelta, GaugeDelta);
            Spec.SetSetByCallerMagnitude(SpiritLevelDelta, static_cast<float>(LevelDelta));
            ASC.ApplyGameplayEffectSpecToSelf(Spec);
        }

        void Cue(UAbilitySystemComponent& ASC, const Core::FString& Event, FVector Position, const FQuat& Rotation, Int32 Variant) {
            static const bool Trace = [] {
                size_t Length{};
                return getenv_s(&Length, nullptr, 0, "MACAW_REPLAY") == 0 && Length > 1;
            }();
            auto* World = Trace ? ASC.GetWorld() : nullptr;
            auto* Manager = World ? World->GetSubsystem<UGameplayCueManager>() : nullptr;
            auto* Audio = World ? World->GetSubsystem<UAudioSubsystem>() : nullptr;
            const auto Before = Manager ? Manager->GetBurstParticleCount() : 0;
            const auto Voices = Audio ? Audio->GetActiveSoundCount() : 0;
            FGameplayCueParameters Params;
            Params.Location = Position;
            Params.bHasLocation = true;
            Params.Rotation = Rotation;
            Params.Variant = Variant;
            // Match only known Hunter events. The caller gates Contact and Counter on combat results.
            if (Event == "Hunter.Swing") ASC.ExecuteGameplayCue(SwingTag, Params);
            else if (Event == "Hunter.SpiritSwing") ASC.ExecuteGameplayCue(SpiritSwingTag, Params);
            else if (Event == "Hunter.IaiDraw") ASC.ExecuteGameplayCue(IaiDrawTag, Params);
            else if (Event == "Hunter.IaiCut") ASC.ExecuteGameplayCue(IaiCutTag, Params);
            else if (Event == "Hunter.IaiConfirm") ASC.ExecuteGameplayCue(IaiConfirmTag, Params);
            else if (Event == "Hunter.Sheathe") ASC.ExecuteGameplayCue(SheatheTag, Params);
            else if (Event == "Hunter.Contact") ASC.ExecuteGameplayCue(ContactTag, Params);
            else if (Event == "Hunter.HammerSweep") ASC.ExecuteGameplayCue(HammerSweepTag, Params);
            else if (Event == "Hunter.HammerWhirl") ASC.ExecuteGameplayCue(HammerWhirlTag, Params);
            else if (Event == "Hunter.HammerGroundShock") ASC.ExecuteGameplayCue(HammerGroundShockTag, Params);
            else if (Event == "Hunter.Counter") ASC.ExecuteGameplayCue(CounterTag, Params);
            else if (Event == "Hunter.Glint") ASC.ExecuteGameplayCue(GlintTag, Params);
            else if (Event == "Hunter.IaiCross") ASC.ExecuteGameplayCue(IaiCrossTag, Params);
            else return;
            if (Manager && Audio)
                MACAW_LOG(LogHunterCue, Log, "f={} {} burst={} voices={}->{} loops={}",
                    std::lround(World->GetTimeSeconds() * 60.f), Event,
                    Manager->GetBurstParticleCount() - Before, Voices,
                    Audio->GetActiveSoundCount(), Manager->GetActiveLoopCount());
        }

        void HammerWindowCue(UAbilitySystemComponent& ASC, int Motion, const FVector& HammerHead, bool WhirlFromE) {
            const bool BasicSwing = Motion >= 1101 && Motion <= 1103;
            const bool Whirl = Motion == 1107 || (Motion >= 1111 && Motion <= 1115);
            auto* Hunter = ASC.GetAvatarActor();
            if ((!BasicSwing && !Whirl) || !Hunter) {
                return;
            }

            // Q는 해머 헤드 방향, W 후속타와 E는 몸통 중심에 붙는 원형 바람
            const FVector Pivot = Hunter->GetActorLocation();
            const FVector Offset = HammerHead - Pivot;
            float WindYaw = Hunter->GetActorTransform().GetRotator().yaw;
            if (BasicSwing && Offset.x * Offset.x + Offset.y * Offset.y > .01f) {
                WindYaw = std::atan2(Offset.y, Offset.x) * 57.2957795f;
            }
            const FVector WindOrigin{Pivot.x, Pivot.y, Pivot.z + std::clamp(Offset.z, -.2f, .65f)};
            Cue(ASC, BasicSwing ? "Hunter.HammerSweep" : "Hunter.HammerWhirl", WindOrigin,
                FQuat{FRotator{0.f, WindYaw, 0.f}}, Whirl && WhirlFromE ? ExpandedHammerWhirl : 0);
        }

        void HammerGroundShockCue(UAbilitySystemComponent& ASC, const FVector& HammerHead) {
            const auto* Hunter = ASC.GetAvatarActor();
            if (!Hunter) {
                return;
            }

            // 실제 해머 아래의 바닥을 선택. 헌터와 적의 캡슐은 투영 대상에서 제외하고 낭떠러지에서는 생성 생략
            const auto* Scene = Hunter->GetWorld()->GetPhysicsScene();
            const FVector Probe{HammerHead.x, HammerHead.y, std::max(HammerHead.z + .15f, Hunter->GetActorLocation().z + .6f)};
            PhysicsRuntime::FBodySweepHit Floor{};
            if (!Scene || !Scene->SweepSphere(Probe, {0.f, 0.f, -3.4f}, Core::FLength::FromBase(.015f), Floor,
                [](const PhysicsRuntime::FBodyInstance& Body) {
                    const auto* Component = Body.GetOwnerComponent();
                    return Component && CoreUObject::Cast<APawn>(Component->GetOwner()) != nullptr;
                }) || Floor.mImpactNormal.z < .5f) {
                return;
            }

            const FVector Up{0.f, 0.f, 1.f};
            const FVector Axis = Up.Cross(Floor.mImpactNormal);
            const float Slope = Axis.Length();
            const FQuat Alignment = Slope > 1.e-4f ? FQuat{Axis / Slope, std::atan2(Slope, Floor.mImpactNormal.z)} : FQuat{};
            const FQuat Facing{FRotator{0.f, Hunter->GetActorTransform().GetRotator().yaw, 0.f}};
            // 망치 머리의 수평 좌표와 접지한 높이를 충격파와 데칼이 함께 사용
            const FVector GroundOrigin{HammerHead.x, HammerHead.y, Floor.mImpactPoint.z + .035f};
            Cue(ASC, "Hunter.HammerGroundShock", GroundOrigin, Alignment * Facing);
        }
    }
}

namespace Engine {
namespace {
    bool RenderHunterCue(ATestCharacter& Player, int Kind, FVector Position) {
        auto* Stance = Player.Stance();
        auto* Visual = Stance && Stance->Ready() ? Stance->Effects() : nullptr;
        if (!Visual) return false;
        const auto C = Stance->CueSnapshot();
        if (Kind == 0 && !C.Echo && (C.Hammer || C.Motion == 128)) Kind = 1;
        Visual->Style(C.Motion, C.Level, C.Counter, C.Echo);
        if (Kind == 2) {
            FVector Tip;
            Player.Hunter.Blade(Position, Tip);
        }
        Visual->Burst(Kind, Position, C.Normal, C.Axis);
        Visual->Publish();
        return true;
    }

    void PlayerBurst(int Kind,AActor& Target,const FGameplayCueParameters& Params,
                     const FGameplayCueEffects& Legacy) {
        auto* World=Target.GetWorld();
        auto* Manager=World?World->GetSubsystem<UGameplayCueManager>():nullptr;
        if (!Manager) return;
        auto* Player=CoreUObject::Cast<ATestCharacter>(&Target);
        if (!Player || !RenderHunterCue(*Player, Kind, Params.Location)) {
            Manager->PlayBurst(Legacy,Target,Params);
            return;
        }
        if (!Legacy.SoundPath.empty()) {
            auto Sound=Legacy;
            Sound.ParticleTemplatePath.clear();
            Manager->PlayBurst(Sound,Target,Params);
        }
    }
}
void GC_HunterContact::OnBurst(AActor& Target,const FGameplayCueParameters& Params) const {
    auto* Player=CoreUObject::Cast<ATestCharacter>(&Target);
    auto* Stance=Player ? Player->Stance() : nullptr;
    if (Stance && Stance->Ready() && !Stance->CueSnapshot().Hammer) {
        auto Blade=BurstEffects;
        const auto C=Stance->CueSnapshot();
        if (C.Motion==155 && !C.Echo) {
            Blade.SoundPath.clear(); // failed Iai: preserve contact VFX only
        } else {
            // Every blade hit shares the heavy hit sound; the light one was buried under the swing.
            Blade.SoundPath=FHunterPose::AssetFolder()+"77872984.masset";
            if (C.Echo && C.Motion!=138) Blade.Volume=0.45f; // Iai multi-hit layer only
        }
        PlayerBurst(0,Target,Params,Blade);
        return;
    }
    PlayerBurst(0,Target,Params,BurstEffects);
}
void GC_HunterCounter::OnBurst(AActor& Target,const FGameplayCueParameters& Params) const {
    auto Effects=BurstEffects;
    auto* Player=CoreUObject::Cast<ATestCharacter>(&Target);
    auto* Stance=Player ? Player->Stance() : nullptr;
    if (Stance && Stance->Ready() && Stance->CueSnapshot().Motion==147)
        Effects.SoundPath=FHunterPose::AssetFolder()+"YadoParry65G60.masset";
    PlayerBurst(2,Target,Params,Effects);
}
void GC_HunterGlint::OnBurst(AActor& Target,const FGameplayCueParameters& Params) const {
    PlayerBurst(3,Target,Params,BurstEffects);
}
void GC_YadoIaiCross::OnBurst(AActor& Target,const FGameplayCueParameters& Params) const {
    // Variant 0 draws the first diagonal, 1 the crossing one. No sound or legacy particle.
    PlayerBurst(Params.Variant ? 5 : 4,Target,Params,BurstEffects);
}
}
