#pragma once

#include <map>
#include "Engine/HunterInput.h"
#include "Engine/AbilitySystem/FActiveGameplayEffect.h"
#include "Core/Math/FVector.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AbilitySystem/FGameplayAbilitySpec.h"

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_HunterStance.generated.h"

namespace Engine {
    class AActor;
    class ATestCharacter;
    class UAbilitySystemComponent;
    class GA_HunterMove;
    class UHunterVfx;

    struct FHunterView {
        bool Ready{}, Hammer{}, ParryOpen{}, CounterEmpowered{}, Landed{}, Whirlwind{};
        int Motion{}, ChargeStage{}, SpiritLevel{}, QuickSheath{};
        float Spirit{}, ColorSeconds{}, WireSeconds{}, ChargeSeconds{}, Stamina{}, MaxStamina{};
        bool CanForesight{}, CanSheathe{}, DrawReady{}, CanHelmBreaker{}, ForesightHasGuard{};
        bool HasSpiritSlashResource{};
        bool ChargeQueued{}, CanChainMovingAttack{}, CanChainSlam{}, HasEvadeStamina{};
        float WireDuration{};
        // HUD: ColorSeconds runs from ColorDuration to 0 while SpiritLevel > 0.
        // CanWire is true when pressing Y this frame starts the wire kick (128).
        float ColorDuration{};
        bool CanWire{};
    };

    // Delayed hits outlive the original motion, but never the avatar.
    UCLASS()
    class GA_HunterAfterCuts final : public UGameplayAbility {
        GENERATED_BODY()
        friend class GA_HunterMove;
        friend class GA_HunterStance;
        void ActivateAbility(const FGameplayEventData*) override {}
        void OnEndAbility(bool) override { AfterCuts.clear(); }
        void Tick(GA_HunterStance& Stance, float Dt);
        struct FAfterCut {
            CoreUObject::TObjectRef<AActor> Target;
            FVector Offset, Normal, Axis;
            std::shared_ptr<struct FDelayedBladeHits> Pattern;
            float Damage, Elapsed{};
            int Next{};
            int Crosses{}; // 155 X-slash cues already shown before the first follow-up
        };
        Core::TArray<FAfterCut> AfterCuts;
    };

    // One activation spans a possession. Motion abilities may end without
    // losing weapon stance or queued input. Resources live in the AttributeSet.
    UCLASS()
    class GA_HunterStance final : public UGameplayAbility {
        GENERATED_BODY()
        void ActivateAbility(const FGameplayEventData*) override;
        void OnEndAbility(bool) override;
        bool Init(ATestCharacter& Owner);
        void Stop();
    public:
        bool Ready() const;
        bool Locked() const;
        FHunterView View() const;
        bool HammerEquipped() const { return Hammer; }
        void SetHammerEquipped(bool NewHammer);
        unsigned LifeSerial() const { return Life; }
        void Point(FVector WorldPoint, bool Select);
        void Action(ECombatAction Button, ECombatEdge Edge, FVector Direction);
        void Tick(float Dt);
        bool TryDefend();
        bool TryMeleeParry(AActor& Attacker,const Core::FString& ComponentName);
        void Contact(FVector Position,FVector Normal,FVector Direction,int Echo=0,bool ViaEffect=false);
        UHunterVfx* Effects() const;
        struct FCueSnapshot {
            int Motion, Level, Echo, Window;
            bool Hammer, Counter;
            FVector Normal, Axis;
        };
        FCueSnapshot CueSnapshot() const;
        void EarnSpirit(float Amount);

        Core::FString Status() const;
        void React();
    private:
        friend class GA_HunterMove;
        friend class GA_YadoSpirit;
        friend class GA_YadoForesight;
        friend class GA_YadoDraw;
        friend class GA_YadoWire;
        friend class GA_HunterAfterCuts;
        friend class FHunterInput;
        void BeginInput();
        void Equip(bool NewHammer);
        void HandlePointer(const FHunterPointerCommand& Command);
        int ChargeLevel() const;
        int HammerNext(ECombatAction Button) const;
        void Follow(FVector Manual);
        bool Blocked() const;
        void Interrupt();
        void Request(int Motion);
        int Resolve(ECombatAction Button) const;
        void Upgrade();
        bool FreeRoundslash(int Motion) const;
        void Finish(bool Cancelled);

        ATestCharacter* Player{};
        CoreUObject::TObjectRef<UAbilitySystemComponent> Asc;
        std::map<const CoreUObject::UClass*, FGameplayAbilitySpecHandle> Skills;
        GA_HunterMove* Active{};
        bool Hammer{}, Following{}, RepeatBasic{}, SavedCursor{};
        float SavedPitch{}, SavedLength{}, Repath{};
        int ChargePose{}, Turns{};
        int NextBasic{1101};
        int QueuedSwings{};
        float ComboGrace{};
        bool SpinHeld{};
        bool Whirlwind{};
        FVector Cursor{}, Destination{}, Waypoint{};
        int Move{}, Locomotion{}, Quick{};
        FActiveGameplayEffectHandle DefenseWindow, CounterBoost, CounterGuard;
        bool ParryAvailable() const;
        bool Countered() const;
        FActiveGameplayEffectHandle RegenEffect;
        void ClearRegen();
        FVector ForesightOrigin{};
        float ForesightRadius{}, ForesightHalfHeight{};
        void ClearDefense();
        void ClearHitEffects();
        unsigned Life{};
        CoreUObject::FDelegateHandle HitStunListener{}, DeathListener{};
        bool Landed{}, Unfocused{}, ReceivedInput{};
        ECombatAction Buffered{};
        FVector Aim{};
        float EndHold{}, Age{}, Rate{1}, BufferTime{}, ColorTime{};
        CoreUObject::TObjectRef<UHunterVfx> Visual;
        FVector ContactNormal{}, ContactAxis{};
        int EchoContact{}, EchoMotion{};
        GA_HunterAfterCuts* Echo() const;
        FGameplayAbilitySpecHandle EchoHandle;
        Core::FString LastResult;
    };
}
