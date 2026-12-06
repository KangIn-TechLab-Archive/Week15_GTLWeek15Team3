#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Asset/Animation/UAnimSequence.h"
#include "GA_Yado.generated.h"

namespace Engine {
    class UBoxComponent;
    // Shared by all victims of one phase, even after the motion has ended.
    struct FDelayedBladeHits {
        int Motion, Count;
        float Delay, Interval, SpiritReward;
        bool Rewarded{};
        bool Confirmed{};
    };
    class GA_HunterStance;
    class UAnimNotifyState_MeleeHit;
    enum class ECombatAction;
    UCLASS(Abstract)
    class GA_HunterMove : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_HunterMove();
        struct FWindowStats { int Begins{}, Ticks{}, Ends{}, NotifyEnds{}, Contacts{}; };
        const FWindowStats& HitWindows() const { return Windows; }
        virtual int FollowUp(const GA_HunterStance&) const;
        int ReleaseCharge(const GA_HunterStance&, bool Moving) const;
        virtual float Damage(const GA_HunterStance&, float Base) const;
        virtual void FirstHit(GA_HunterStance&);
    protected:
        bool ForesightRoundslash{};
        float PhaseCost{};
        virtual void BeginPhase(GA_HunterStance&,int Motion);
        virtual void PlayCounterCue(GA_HunterStance&);
        virtual void OnCounter(GA_HunterStance&) {}
        friend class GA_HunterAfterCuts;
        std::shared_ptr<FDelayedBladeHits> DelayedHits;
        virtual std::shared_ptr<FDelayedBladeHits> HitPattern(const GA_HunterStance&) const { return {}; }
        void StartMotion(int Motion, const FGameplayEventData& Request);
        virtual FGameplayTag BladeTag() const { return {}; }
        virtual UBoxComponent* HitBox() const { return nullptr; }
        virtual void TrailFrames(int,float&,float&) const {}
    private:
        friend class GA_HunterStance;
        void ContinuePhase(int Motion, bool FromForesight=false);
        void Advance(GA_HunterStance& C, float Dt);
        void Sweep(GA_HunterStance& C, float From, float To);
        void ChargeTick(GA_HunterStance& C, float Dt);
        bool TryDefend(GA_HunterStance& C);
        FWindowStats Windows;
        void PrepareHammerWindows(int Motion,const Asset::UAnimSequence& Sequence);
        Core::TArray<Asset::FAnimNotifyEvent> HammerKeys;
        std::shared_ptr<UAnimNotifyState_MeleeHit> BladeState;
        Uint64 BladeWindowId{};
        void OnBladeEvent(const FGameplayEventData& Event);
        void ListenForBlade();
        int PendingWindow{-1};
        int OpenWindow{-1};
        void CloseHitWindow();
        int Strike{-1};
        float SampleAge{};
        bool bHammerWhirlFromE{};
        Core::TArray<CoreUObject::TObjectRef<AActor>> Victims;
    public:
        EAbilityActivationResult CanActivateForRequest(const FGameplayEventData*) const override;
        void ActivateAbility(const FGameplayEventData*) override;
        void OnEndAbility(bool Cancelled) override;
    };
    UCLASS(Abstract)
    class GA_YadoBase : public GA_HunterMove {
        GENERATED_BODY()
    protected:
        UBoxComponent* HitBox() const override;
        void ActivateAbility(const FGameplayEventData*) override;
    public:
        float Damage(const GA_HunterStance&,float Base) const override;
    };

    UCLASS()
    class GA_YadoBasic final : public GA_YadoBase {
        GENERATED_BODY()
    public:
        GA_YadoBasic();
        void FirstHit(GA_HunterStance&) override;
    protected:
        FGameplayTag BladeTag() const override;
        void TrailFrames(int M,float& Begin,float& End) const override { if(M==101) { Begin=53; End=63; } }
    };

    UCLASS()
    class GA_YadoThrust final : public GA_YadoBase {
        GENERATED_BODY()
    public:
        GA_YadoThrust();
        FGameplayTag BladeTag() const override;
        void FirstHit(GA_HunterStance&) override;
    };
    UCLASS()
    class GA_YadoFadeSlash final : public GA_YadoBase {
        GENERATED_BODY()
    public:
        GA_YadoFadeSlash();
        FGameplayTag BladeTag() const override;
        void FirstHit(GA_HunterStance&) override;
    };
    UCLASS(Abstract)
    class GA_GrajiBase : public GA_HunterMove {
        GENERATED_BODY()
    public:
        FGameplayTag BladeTag() const override;
        UBoxComponent* HitBox() const override;
    };
    UCLASS()
    class GA_GrajiSide final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_GrajiSide();
    };
    UCLASS()
    class GA_GrajiChargedSwing final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_GrajiChargedSwing();
    };
    UCLASS()
    class GA_GrajiUppercut final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_GrajiUppercut();
    };
    UCLASS()
    class GA_GrajiChargedSlam final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_GrajiChargedSlam();
    };
    UCLASS()
    class GA_Graji final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_Graji();
    };
    UCLASS()
    class GA_YadoSpirit final : public GA_YadoBase {
        GENERATED_BODY()
    public:
        GA_YadoSpirit();
        void BeginPhase(GA_HunterStance&,int) override;
        FGameplayTag BladeTag() const override;
        void FirstHit(GA_HunterStance&) override;
    };
    UCLASS()
    class GA_YadoForesight final : public GA_YadoBase {
        GENERATED_BODY()
    public:
        GA_YadoForesight();
        void PlayCounterCue(GA_HunterStance&) override;
        void BeginPhase(GA_HunterStance&,int) override;
        FGameplayTag BladeTag() const override;
        void OnCounter(GA_HunterStance&) override;
    };
    UCLASS()
    class GA_YadoDraw final : public GA_YadoBase {
        GENERATED_BODY()
    public:
        GA_YadoDraw();
        void OnCounter(GA_HunterStance&) override;
        std::shared_ptr<FDelayedBladeHits> HitPattern(const GA_HunterStance&) const override;
        void BeginPhase(GA_HunterStance&,int) override;
        FGameplayTag BladeTag() const override;
        void FirstHit(GA_HunterStance&) override;
        int FollowUp(const GA_HunterStance&) const override;
        float Damage(const GA_HunterStance&,float) const override;
    };
    UCLASS()
    class GA_YadoWire final : public GA_YadoBase {
        GENERATED_BODY()
    public:
        GA_YadoWire();
        void FirstHit(GA_HunterStance&) override;
        void OnEndAbility(bool Cancelled) override;
        void BeginPhase(GA_HunterStance&,int) override;
        FGameplayTag BladeTag() const override;
        int FollowUp(const GA_HunterStance&) const override;
        UBoxComponent* HitBox() const override;
    };
    UCLASS()
    class GA_GrajiCharge final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_GrajiCharge();
        int Stage() const { return Elapsed>=1.6f ? 3 : Elapsed>=.8f ? 2 : 1; }
    private:
        friend class GA_HunterStance;
        friend class GA_HunterMove;
        float Elapsed{};
    };
    UCLASS()
    class GA_GrajiSpin final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_GrajiSpin();
    };
    UCLASS()
    class GA_GrajiSlam final : public GA_GrajiBase {
        GENERATED_BODY()
    public:
        GA_GrajiSlam();
    };
    UCLASS()
    class GA_HunterEvade final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_HunterEvade();
    };
}
