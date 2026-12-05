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
#include <cstring>
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")

namespace Engine {
using namespace HunterRules;
using A = ECombatAction;
namespace {
    // A hardware cursor stays at the sampled pixel even between camera frames.
    HCURSOR Triangle() {
        struct Shape {
            HCURSOR Handle{};
            Shape() {
                BYTE Mask[128], Fill[128]{};
                memset(Mask, 0xff, sizeof Mask);
                for (int y=0; y<=20; ++y) {
                    for (int x=0; x<=y; ++x) {
                        int i=y*4+x/8;
                        BYTE bit=BYTE(0x80>>(x%8));
                        Mask[i]&=~bit;
                        if (x>0 && x<y && y<20) Fill[i]|=bit;
                    }
                }
                Handle=CreateCursor(GetModuleHandle(nullptr),0,0,32,32,Mask,Fill);
            }
            ~Shape() { if (Handle) DestroyCursor(Handle); }
        };
        static Shape Cursor;
        return Cursor.Handle;
    }

    HWND PointerWindow{};
    const GA_HunterStance* Owner{};
    bool Embedded{};
    HCURSOR Previous{};
    LRESULT CALLBACK PointerProc(HWND Window, UINT Msg, WPARAM W, LPARAM L, UINT_PTR, DWORD_PTR) {
        if (Msg==WM_SETCURSOR && LOWORD(L)==HTCLIENT && GetFocus()==Window && (!Embedded || GetCapture()==Window)) {
            SetCursor(Triangle());
            return TRUE;
        }
        // Button-up can transiently drop capture before PIE reacquires it.
        // Keep absolute mode until gameplay or window focus actually ends.
        if (Msg==WM_KILLFOCUS || Msg==WM_NCDESTROY)
            FHunterInput::ReleasePointer(Owner);
        return DefSubclassProc(Window,Msg,W,L);
    }

    bool SamplePointer(const GA_HunterStance& C, bool PIE, FVector2& Pixel, FVector2& Size) {
        HWND Window=GetFocus();
        POINT Mouse{};
        RECT Bounds{};
        if (!Window || Window!=GetActiveWindow() || !GetCursorPos(&Mouse)) return false;
        if (PIE) {
            if (GetCapture()!=Window || !GetClipCursor(&Bounds)) return false;
        } else if (!ScreenToClient(Window,&Mouse) || !GetClientRect(Window,&Bounds)) return false;
        if (!PtInRect(&Bounds,Mouse)) return false;
        Pixel={float(Mouse.x-Bounds.left),float(Mouse.y-Bounds.top)};
        Size={float(Bounds.right-Bounds.left),float(Bounds.bottom-Bounds.top)};
        if (Owner!=&C || PointerWindow!=Window) {
            FHunterInput::ReleasePointer(Owner);
            if (!Triangle() || !SetWindowSubclass(Window,PointerProc,1,0)) return false;
            Owner=&C;
            PointerWindow=Window;
            Embedded=PIE;
            Previous=GetCursor();
            SetPropW(Window,L"Macaw.AbsolutePointer",Triangle());
        }
        SetCursor(Triangle());
        return true;
    }
}

void FHunterInput::ReleasePointer(const GA_HunterStance* C) {
    if (!Owner || Owner!=C) return;
    RemoveWindowSubclass(PointerWindow,PointerProc,1);
    RemovePropW(PointerWindow,L"Macaw.AbsolutePointer");
    if (GetCursor()==Triangle()) SetCursor(Previous);
    PointerWindow=nullptr;
    Owner=nullptr;
}

void FHunterInput::Keyboard(GA_HunterStance& C, const Core::FInput& Input, FVector Direction) {
    if (!C.Ready()) return;
    if (Input.LostFocusThisFrame() || !Input.IsFocused() || !Input.IsGameInputEnabled()) {
        C.Action(A::None, ECombatEdge::Cancel, {});
        ReleasePointer(&C);
        C.Unfocused = true;
        return;
    }
    C.BeginInput();
    constexpr auto Route = Core::EInputRoute::Game;
    if (C.Hammer) { Pointer(C,Input); return; }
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
void FHunterInput::Pointer(GA_HunterStance& C, const Core::FInput& Input) {
    using K=Core::EKey;
    constexpr auto Route=Core::EInputRoute::Game;
    auto Press=[&](K Key){ return Input.WasPressed(Key,Route); };
    if (Press(K::P)) C.Log("inspect");
    if (!C.Blocked() && Press(K::B)) { C.Action(A::Equip,ECombatEdge::Press,{}); return; }
    auto* Camera=C.Player->GetWorld()->GetActiveCamera();
    FVector2 Pixel{}, Size{};
    const bool Sample=SamplePointer(C,C.Player->GetWorld()->GetWorldType()!=EWorldType::Game,Pixel,Size);
    if (!Sample && GetFocus()!=PointerWindow) ReleasePointer(&C);
    if (C.Blocked()) return;
    bool Valid=false;
    FSceneView View;
    FRay Ray;
    if (Sample && Camera && Camera->GetCameraView(Size,View) &&
        View.Deproject(Pixel,Ray) && Ray.mDirection.z<-.04f) {
        auto Origin=C.Player->GetActorLocation();
        float Z=Origin.z-C.Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
        float Distance=(Z-Ray.mOrigin.z)/Ray.mDirection.z;
        auto Pos=Ray.mOrigin+Ray.mDirection*Distance;
        Valid=Distance>0 && std::isfinite(Pos.x) && std::isfinite(Pos.y);
        if (Valid) C.Point(Pos,false);
    }
    if (Press(K::Space)) {
        C.Action(A::Evade,ECombatEdge::Press,C.Cursor);
        // If stamina blocked the dash, still process a simultaneous W release.
        if (!C.Active || !C.ChargeLevel()) return;
    }
    C.HandlePointer({Valid && Press(K::MouseRight), Input.IsDown(K::Q,Route),
        Press(K::E), !Input.IsDown(K::E,Route) || Input.WasReleased(K::E,Route),
        Press(K::W),Input.IsDown(K::W,Route),Input.WasReleased(K::W,Route),
        Press(K::Q)});
}
}
