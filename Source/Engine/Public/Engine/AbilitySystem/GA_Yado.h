#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Yado.generated.h"

namespace Engine {
    class FHunterCombat;
    enum class ECombatAction;
    UCLASS(Abstract)
    class GA_HunterMove : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_HunterMove();
        static int Resolve(const FHunterCombat&, ECombatAction);
        static int HammerNext(const FHunterCombat&, ECombatAction);
        int FollowUp(const FHunterCombat&) const;
        int ReleaseCharge(const FHunterCombat&, bool Moving) const;
        float Damage(const FHunterCombat&, float Base) const;
        void FirstHit(FHunterCombat&);
    private:
        friend class FHunterCombat;
        void ContinuePhase(int Motion);
    public:
        EAbilityActivationResult CanActivateAbility() const override;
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
        friend class FHunterCombat;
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
