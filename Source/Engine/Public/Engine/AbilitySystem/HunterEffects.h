#pragma once

#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "Engine/AbilitySystem/FActiveGameplayEffect.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "Engine/AbilitySystem/UGameplayEffectExecutionCalculation.h"
#include "HunterEffects.generated.h"

namespace Engine {
    namespace HunterEffects { bool TryUseHealingFlask(UAbilitySystemComponent& ASC); }
    UCLASS()
    class GE_HunterDead final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterDead();
    };
    UCLASS()
    class GE_HunterRevive final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterRevive();
    };
    UCLASS()
    class GE_HunterHitStun final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterHitStun();
    };
    UCLASS()
    class GE_YadoSpiritRegen final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_YadoSpiritRegen();
    };
    UCLASS()
    class GE_YadoWireCooldown final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_YadoWireCooldown();
    };
    UCLASS()
    class GE_IaiParryWindow final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_IaiParryWindow();
    };
    UCLASS()
    class GE_ForesightWindow final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_ForesightWindow();
    };
    UCLASS()
    class GE_HunterHitProtection final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterHitProtection();
    };
    // 간파(147)·발도 기인베기(155) 패링 성공부터 그 모션이 끝날 때까지의 무적. 보스방에서도 유지
    UCLASS()
    class GE_YadoCounterProtection final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_YadoCounterProtection();
    };
    UCLASS()
    class GE_HunterEvadeWindow final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterEvadeWindow();
    };
    UCLASS()
    class GE_YadoCounterEmpowered final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_YadoCounterEmpowered();
    };
    UCLASS()
    class GE_GrajiBuildup final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_GrajiBuildup();
    };
    UCLASS()
    class GE_GrajiStun final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_GrajiStun();
    };
    struct FHunterLoadout {
        bool Hammer{};
        int Quick{};
        float ColorTime{};
    };
    // Independent of Demo Focus, Mana and any future hammer charge.
    UCLASS()
    class UHunterAttributeSet : public Engine::UCharacterBaseAttributeSet {
        GENERATED_BODY()
    public:
        FHunterLoadout Loadout;
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, MaxStamina)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, Stamina)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, Spirit)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, SpiritLevel)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, MaxFlaskCharges)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, FlaskCharges)
        void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;
        bool ApplyDeathState(UAbilitySystemComponent& ASC) override;
        FActiveGameplayEffectHandle DeathEffect() const { return DeadHandle; }
        void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& Value) const override;
        void PreAttributeChange(const FGameplayAttribute& Attribute, float& Value) override;
        void PostAttributeChange(const FGameplayAttribute& Attribute, float Previous, float Value) override;
    private:
        friend bool HunterEffects::TryUseHealingFlask(UAbilitySystemComponent& ASC);
        bool UsingFlask = false;
        bool ResolvingDamage = false;
        FActiveGameplayEffectHandle DeadHandle;
        UPROPERTY(Transient)
        FGameplayAttributeData mMaxStamina{100.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mStamina{100.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mSpirit{0.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mSpiritLevel{0.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mMaxFlaskCharges{3.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mFlaskCharges{3.f};
    };

    UCLASS()
    class UHunterStaminaExecution : public UGameplayEffectExecutionCalculation {
        GENERATED_BODY()
    public:
        void Execute(const FGameplayEffectSpec&, UAbilitySystemComponent*,
                     UAbilitySystemComponent& Target, FOutput& Out) const override;
    };

    UCLASS()
    class GE_YadoForesightSuccess final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_YadoForesightSuccess();
    };

    UCLASS()
    class GE_HunterBladeContact final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterBladeContact();
    };

    UCLASS()
    class GE_HunterEvadeCost : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterEvadeCost();
    };

    UCLASS()
    class GE_HunterHealingFlask final : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterHealingFlask();
    };

    UCLASS()
    class GE_HunterStaminaRegenDelay : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterStaminaRegenDelay();
    };

    UCLASS()
    class GE_HunterStaminaRegen : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterStaminaRegen();
    };

    UCLASS()
    class GE_HunterSpirit : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_HunterSpirit();
    };

    UCLASS()
    class GC_HunterSwing : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterSwing();
    };

    UCLASS()
    class GC_HunterSpiritSwing : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterSpiritSwing();
    };

    UCLASS()
    class GC_YadoIaiDraw final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_YadoIaiDraw();
    };

    UCLASS()
    class GC_YadoIaiConfirm final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_YadoIaiConfirm();
    };

    UCLASS()
    class GC_YadoIaiCut final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_YadoIaiCut();
    };

    UCLASS()
    class GC_HunterSheathe : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterSheathe();
    };

    UCLASS()
    class GC_HunterContact : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterContact();
        void OnBurst(AActor&,const FGameplayCueParameters&) const override;
    };

    // 해머 기본 연타의 한 타에 대응하는 검격형 바람
    UCLASS()
    class GC_HunterHammerSweep final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterHammerSweep();
    };

    // 차지 해제와 회전 공격의 타격 구간에 몸을 따라가는 바람
    UCLASS()
    class GC_HunterHammerWhirl final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterHammerWhirl();
        void OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const override;
    };

    // 지면 충격파와 노멀 데칼을 같은 단발 액터에 배치
    UCLASS()
    class GC_HunterHammerGroundShock final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterHammerGroundShock();
        void OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const override;
    };

    // 권속의 공격으로 헌터 체력이 감소했을 때 단발 명중음 재생
    UCLASS()
    class GC_KindredImpact final : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_KindredImpact();
    };

    UCLASS()
    class GC_HunterCounter : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterCounter();
        void OnBurst(AActor&,const FGameplayCueParameters&) const override;
    };

    UCLASS()
    class GC_YadoForesightSuccess final : public GC_HunterCounter {
        GENERATED_BODY()
    public:
        GC_YadoForesightSuccess();
    };

    // 155 parry counter: two crossing slash flashes before the delayed follow-up hits. Presentation only.
    UCLASS()
    class GC_YadoIaiCross : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_YadoIaiCross();
        void OnBurst(AActor&,const FGameplayCueParameters&) const override;
    };

    UCLASS()
    class GC_HunterGlint : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_HunterGlint();
        void OnBurst(AActor&,const FGameplayCueParameters&) const override;
    };

    namespace HunterEffects {
        void AddHeadStrike(UAbilitySystemComponent& Source,UAbilitySystemComponent& Target);
        bool Init(UAbilitySystemComponent& ASC);
        bool TryUseHealingFlask(UAbilitySystemComponent& ASC);
        bool TryRevive(UAbilitySystemComponent& ASC);
        // 보스방처럼 피격 무적 없이 경직만 거는 규칙. PlayerState와 함께 사라지는 태그로 유지
        void DisableHitProtection(UAbilitySystemComponent& ASC);
        float Spirit(const UAbilitySystemComponent& ASC);
        int Level(const UAbilitySystemComponent& ASC);
        void Change(UAbilitySystemComponent& ASC, float GaugeDelta, int LevelDelta = 0);
        void Cue(UAbilitySystemComponent& ASC, const Core::FString& Event, FVector Position, const FQuat& Rotation = {}, Int32 Variant = 0);
        void HammerWindowCue(UAbilitySystemComponent& ASC, int Motion, const FVector& HammerHead, bool WhirlFromE);
        void HammerGroundShockCue(UAbilitySystemComponent& ASC, const FVector& HammerHead);
    }
}
