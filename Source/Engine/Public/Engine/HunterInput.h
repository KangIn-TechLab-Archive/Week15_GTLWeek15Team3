#pragma once
#include "Core/Input.h"
#include "Core/Math/FVector.h"

namespace Engine {
    class GA_HunterStance;
    enum class ECombatAction { None, Equip, Evade, Counter, Special, Weapon, Primary, Secondary, QuickSheath, Inspect, Face, Fade, Kick };
    enum class ECombatEdge { Press, Hold, Release, Cancel };
    struct FCombatBinding { ECombatAction Action; Core::EKey Key; };
    inline constexpr FCombatBinding CombatBindings[]{
        {ECombatAction::QuickSheath, Core::EKey::O}, {ECombatAction::Inspect, Core::EKey::P},
        {ECombatAction::Face, Core::EKey::T}, {ECombatAction::Kick, Core::EKey::Y},
        {ECombatAction::Equip, Core::EKey::B}, {ECombatAction::Evade, Core::EKey::I},
        {ECombatAction::Counter, Core::EKey::U}, {ECombatAction::Special, Core::EKey::L},
        {ECombatAction::Evade, Core::EKey::Space},
        {ECombatAction::Secondary, Core::EKey::MouseRight},
        {ECombatAction::Weapon, Core::EKey::MouseX1}, {ECombatAction::Weapon, Core::EKey::K},
        {ECombatAction::Primary, Core::EKey::MouseLeft}, {ECombatAction::Primary, Core::EKey::J},
        {ECombatAction::Secondary, Core::EKey::H}
    };

    struct FHunterPointerCommand {
        bool Walk, RepeatHeld, Spin, SpinReleased, Charge, ChargeHeld, ChargeReleased;
        bool Primary;
    };

    class FHunterInput {
    public:
        static void ReleasePointer(const GA_HunterStance*);
        void Keyboard(GA_HunterStance&, const Core::FInput&, FVector Direction);
        void ClearClick() { PendingClick = {}; }
    private:
        void Pointer(GA_HunterStance&, const Core::FInput&);
        FCombatBinding PendingClick{};
        float ClickAt{};
        FVector ClickDirection{};
    };

    // Snapshot only: selecting an action cannot change resources or cancel a skill.
    struct FHunterSelection {
        bool Hammer, Landed, Countered;
        int Move, NextBasic, Turns;
    };

    class FHunterActionSelector {
    public:
        static int SwordCombo(int Motion, ECombatAction);
        static int Resolve(const FHunterSelection&, ECombatAction);
        static int HammerNext(const FHunterSelection&, ECombatAction);
        static int Evade(bool Hammer, float YawDegrees, FVector Direction);
    };
}
