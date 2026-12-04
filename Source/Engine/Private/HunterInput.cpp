#include "Engine/HunterInput.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/FSceneView.h"
#include "Engine/UWorld.h"
#include "Core/Math/FRay.h"
#include "AbilitySystem/HunterMoveRules.h"
#include <Windows.h>
#include <cmath>

namespace Engine {
using namespace HunterRules;
using A = ECombatAction;
void FHunterInput::Keyboard(GA_HunterStance& C, const Core::FInput& Input, FVector Direction) {
    if (!C.Ready()) return;
    if (Input.LostFocusThisFrame() || !Input.IsFocused() || !Input.IsGameInputEnabled()) {
        C.Action(A::None, ECombatEdge::Cancel, {});
        C.Unfocused = true;
        return;
    }
    C.Unfocused = false;
    C.ReceivedInput = true;
    constexpr auto Route = Core::EInputRoute::Game;
    auto& Loadout=C.Asc->GetAttributeSet<UHunterAttributeSet>()->Loadout;
    C.Quick=Loadout.Quick;
    C.ColorTime=Loadout.ColorTime;
    if (C.Hammer!=Loadout.Hammer) C.Equip(Loadout.Hammer);
    if (C.Hammer) { Pointer(C,Input,Direction); return; }
    using Key = Core::EKey;
    auto Press = [&](Key K) { return Input.WasPressed(K,Route); };
    auto Down = [&](Key K) { return Input.IsDown(K,Route) || Press(K); };
    auto Pair = [&](Key X, Key Y) { return Down(X) && Down(Y) && (Press(X) || Press(Y)); };
    A Chord = A::None;
    if (Attack(C.Move) && Pair(Key::MouseX1,Key::Space)) Chord = A::Special;
    else if (Attack(C.Move) && Pair(Key::MouseX1,Key::MouseRight)) Chord = A::Counter;
    else if ((!C.Active || Attack(C.Move)) && Pair(Key::MouseLeft,Key::MouseRight)) Chord = A::Fade;
    if (Chord != A::None && !Press(Key::B) && !Press(Key::I)) {
        PendingClick = {};
        C.Action(Chord,ECombatEdge::Press,Direction);
        return;
    }
    // Allow adjacent-frame clicks to form a chord before committing a single.
    // Draw counters are always immediate. Never carry a click across a move.
    float Now = C.Player->GetWorld()->GetTimeSeconds();
    if (PendingClick.Action != A::None &&
        (!Down(PendingClick.Key) || Now-ClickAt >= .055f)) {
        auto Pending = PendingClick.Action;
        PendingClick = {};
        if (!Press(Key::B) && !Press(Key::I)) C.Action(Pending,ECombatEdge::Press,ClickDirection);
    }
    bool Consumed = false;
    for (auto Bind : CombatBindings) {
        if (Input.WasPressed(Bind.Key, Route)) {
            if (!Consumed) {
                bool Wait = ((Bind.Key==Key::MouseLeft || Bind.Key==Key::MouseRight) && (!C.Active || Attack(C.Move))) ||
                    ((Bind.Key==Key::MouseX1 || Bind.Key==Key::Space) && Attack(C.Move));
                if (Wait && Input.IsDown(Bind.Key,Route) && !C.Blocked()) {
                    PendingClick = Bind;
                    ClickAt = Now;
                    ClickDirection = Direction;
                } else C.Action(Bind.Action,ECombatEdge::Press,Direction);
            }
            if (Bind.Action != A::Inspect && Bind.Action != A::QuickSheath && Bind.Action != A::Face) Consumed = true;
        } else if (Input.IsDown(Bind.Key, Route)) C.Action(Bind.Action,ECombatEdge::Hold,Direction);
        if (Input.WasReleased(Bind.Key, Route)) C.Action(Bind.Action,ECombatEdge::Release,Direction);
    }
}
void FHunterInput::Pointer(GA_HunterStance& C, const Core::FInput& Input,FVector Direction) {
    using K=Core::EKey;
    constexpr auto Route=Core::EInputRoute::Game;
    auto Press=[&](K Key){ return Input.WasPressed(Key,Route); };
    if (Press(K::P)) C.Log("inspect");
    if (C.Blocked()) return;
    if (Press(K::B)) { C.Action(A::Equip,ECombatEdge::Press,{}); return; }
    if (Press(K::Space) || Press(K::I)) { C.Action(A::Evade,ECombatEdge::Press,Direction); return; }
    auto* Camera=C.Player->GetWorld()->GetActiveCamera();
    float Angle=(Camera?Camera->GetTransform().GetRotator().yaw:0)*.0174532925f;
    FVector Forward{std::cos(Angle),std::sin(Angle),0}, Right{-Forward.y,Forward.x,0};
    auto Delta=Input.GetMouseDelta(Route);
    C.Cursor+=Right*(Delta.x*.014f)-Forward*(Delta.y*.018f);
    if (C.Cursor.Length()>7) C.Cursor=C.Cursor.Normalized()*7;
    // Standalone coordinates are client pixels. Embedded PIE captures relative
    // motion instead; there the ground marker is the authoritative cursor.
    RECT Client{};
    FSceneView View;
    FRay Ray;
    if (Camera && C.Player->GetWorld()->GetWorldType()==EWorldType::Game &&
        GetClientRect(GetActiveWindow(),&Client) &&
        Camera->GetCameraView({float(Client.right),float(Client.bottom)},View) &&
        View.Deproject(Input.GetMousePosition(Route),Ray) && Ray.mDirection.z<-.04f) {
        auto Origin=C.Player->GetActorLocation();
        float Z=Origin.z-C.Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
        auto Pos=Ray.mOrigin+Ray.mDirection*((Z-Ray.mOrigin.z)/Ray.mDirection.z);
        C.Cursor=Pos-Origin; C.Cursor.z=0;
    }
    const bool Spin = Press(K::MouseX2) || Press(K::Q);
    if (!C.Active && Spin) SpinKey = Press(K::MouseX2) ? K::MouseX2 : K::Q;
    C.HandlePointer({Press(K::MouseRight), Input.IsDown(K::MouseLeft,Route),
        Spin, SpinKey==K::None || !Input.IsDown(SpinKey,Route) || Input.WasReleased(SpinKey,Route),
        Press(K::MouseX1),Input.IsDown(K::MouseX1,Route),Input.WasReleased(K::MouseX1,Route),
        Press(K::J), Press(K::MouseLeft), Press(K::H)}, Direction);
}
}
