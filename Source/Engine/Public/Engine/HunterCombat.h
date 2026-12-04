#pragma once

#include <map>
#include "Engine/HunterInput.h"
#include "Engine/AbilitySystem/FActiveGameplayEffect.h"
#include "Core/Math/FVector.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AbilitySystem/FGameplayAbilitySpec.h"

namespace Engine {
    class AActor;
    class ATestCharacter;
    class UAbilitySystemComponent;
    class GA_HunterMove;
    class UHunterVfx;
    class USphereComponent;

    struct FHunterCombatView {
        bool Ready{}, Hammer{}, ParryOpen{}, CounterEmpowered{}, Landed{}, Whirlwind{};
        int Motion{}, ChargeStage{}, SpiritLevel{}, QuickSheath{};
        float Spirit{}, ColorSeconds{}, WireSeconds{}, ChargeSeconds{};
    };

    // Owned by the possessed character. Only the active ability drives attack time.
    class FHunterCombat {
    public:
        bool Init(ATestCharacter& Owner);
        bool Ready() const;
        bool Locked() const;
        FHunterCombatView View() const;
        bool HammerEquipped() const { return Hammer; }
        void Point(FVector WorldPoint, bool Select);
        void Action(ECombatAction Button, ECombatEdge Edge, FVector Direction);
        void Tick(float Dt);
        void Stop();
        bool TryDefend();
        void React();
        void Contact(FVector Position,FVector Normal,FVector Direction,int Echo=0);
        bool RenderCue(int Kind,FVector Position);
        UHunterVfx* Effects() const;

        Core::FString Status() const;
        Core::FString Capture() const;
        bool Restore(const Core::FString& Value);

    private:
        friend class GA_HunterMove;
        friend class FHunterInput;
        friend class FHunterActionSelector;
        void Equip(bool NewHammer);
        void HandlePointer(const FHunterPointerCommand& Command, FVector Direction);
        void ChargeTick(float Dt);
        int ChargeLevel() const;
        int HammerNext(ECombatAction Button) const;
        void Follow(FVector Manual);
        bool Blocked() const;
        void Interrupt();
        void Request(int Motion);
        int Resolve(ECombatAction Button) const;
        void Advance(float Dt);
        void Sweep(float From, float To);
        void Log(const char* Reason) const;
        void Upgrade();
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
        Core::EKey SpinKey{Core::EKey::None};
        bool Whirlwind{};
        FVector Cursor{}, Destination{}, Waypoint{};
        CoreUObject::TObjectRef<USphereComponent> Marker;
        int Requested{}, Move{}, Locomotion{}, Quick{}, Strike{-1};
        FActiveGameplayEffectHandle DefenseWindow, CounterBoost;
        bool ParryAvailable() const;
        bool Countered() const;
        FActiveGameplayEffectHandle RegenEffect;
        void ClearRegen();
        void ClearDefense();
        bool Landed{}, Reacting{}, Unfocused{}, ReceivedInput{};
        ECombatAction Buffered{};
        FVector Aim{};
        float EndHold{}, Age{}, Rate{1}, BufferTime{}, ColorTime{};
        CoreUObject::TObjectRef<UHunterVfx> Visual;
        FVector ContactNormal{}, ContactAxis{};
        int EchoContact{};
        float SampleAge{};
        struct FAfterCut {
            CoreUObject::TObjectRef<AActor> Target;
            FVector Offset, Normal, Axis;
            float Damage, Elapsed{};
            int Next{};
        };
        Core::TArray<FAfterCut> AfterCuts;
        void TickAfterCuts(float Dt);
        Core::FString LastResult;
        Core::TArray<CoreUObject::TObjectRef<AActor>> Victims;
    };
}
