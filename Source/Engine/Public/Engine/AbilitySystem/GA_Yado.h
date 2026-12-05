#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Yado.generated.h"

namespace Engine {
    class GA_HunterStance;
    enum class ECombatAction;
    UCLASS(Abstract)
    class GA_HunterMove : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_HunterMove();
        int FollowUp(const GA_HunterStance&) const;
        int ReleaseCharge(const GA_HunterStance&, bool Moving) const;
        float Damage(const GA_HunterStance&, float Base) const;
        void FirstHit(GA_HunterStance&);
    private:
        friend class GA_HunterStance;
        void ContinuePhase(int Motion);
        void Advance(GA_HunterStance& C, float Dt);
        void Sweep(GA_HunterStance& C, float From, float To);
        void ChargeTick(GA_HunterStance& C, float Dt);
        bool TryDefend(GA_HunterStance& C);
        int Strike{-1};
        float SampleAge{};
        Core::TArray<CoreUObject::TObjectRef<AActor>> Victims;
    public:
        EAbilityActivationResult CanActivateForRequest(const FGameplayEventData*) const override;
        void ActivateAbility(const FGameplayEventData*) override;
        void OnEndAbility(bool Cancelled) override;
    };
    UCLASS()
    class GA_Yado final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_Yado();
    };
    UCLASS()
    class GA_Graji final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_Graji();
    };
    UCLASS()
    class GA_YadoSpirit final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_YadoSpirit();
    };
    UCLASS()
    class GA_YadoForesight final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_YadoForesight();
    };
    UCLASS()
    class GA_YadoDraw final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_YadoDraw();
    };
    UCLASS()
    class GA_YadoWire final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_YadoWire();
    };
    UCLASS()
    class GA_GrajiCharge final : public GA_HunterMove {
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
    class GA_GrajiSpin final : public GA_HunterMove {
        GENERATED_BODY()
    public:
        GA_GrajiSpin();
    };
    UCLASS()
    class GA_GrajiSlam final : public GA_HunterMove {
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
