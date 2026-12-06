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
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")

namespace Engine {
using namespace HunterRules;
using A = ECombatAction;
namespace {
    // Fallback when a 32-bit cursor cannot be created: the 09-A monochrome triangle.
    HCURSOR CreateTriangle() {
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
        return CreateCursor(GetModuleHandle(nullptr),0,0,32,32,Mask,Fill);
    }

    float SegmentDistance(float X, float Y, const float* A, const float* B) {
        const float Dx=B[0]-A[0], Dy=B[1]-A[1];
        const float T=std::clamp(((X-A[0])*Dx+(Y-A[1])*Dy)/(Dx*Dx+Dy*Dy),0.f,1.f);
        return std::hypot(X-A[0]-T*Dx,Y-A[1]-T*Dy);
    }

    // Notched arrow head drawn in code: light border, metallic gray fill, dark rim for bright ground.
    // The tip covers pixel (0,0), the hot spot, so aim and right-click destinations match the triangle.
    HCURSOR CreateArrow() {
        const int N=std::clamp(GetSystemMetrics(SM_CXCURSOR),32,128);
        const float Scale=N/32.f;
        // 32 px design units: tip, left wing, notch, right wing.
        constexpr float P[4][2]{{.5f,.5f},{3.f,21.f},{8.5f,14.5f},{16.f,15.f}};
        BITMAPINFO Info{};
        Info.bmiHeader={sizeof(BITMAPINFOHEADER),N,-N,1,32,BI_RGB};
        void* Bits{};
        HDC Screen=GetDC(nullptr);
        HBITMAP Color=CreateDIBSection(Screen,&Info,DIB_RGB_COLORS,&Bits,nullptr,0);
        ReleaseDC(nullptr,Screen);
        if (!Color) return nullptr;
        auto* Pixels=static_cast<DWORD*>(Bits);
        constexpr int Samples=4;
        for (int y=0; y<N; ++y) for (int x=0; x<N; ++x) {
            float R{}, G{}, B{}, Alpha{};
            for (int s=0; s<Samples*Samples; ++s) {
                const float U=(x+(s%Samples+.5f)/Samples)/Scale, V=(y+(s/Samples+.5f)/Samples)/Scale;
                bool Inside=false;
                float Edge=1e9f;
                for (int i=0, j=3; i<4; j=i++) {
                    if ((P[i][1]>V)!=(P[j][1]>V) && U<(P[j][0]-P[i][0])*(V-P[i][1])/(P[j][1]-P[i][1])+P[i][0]) Inside=!Inside;
                    Edge=(std::min)(Edge,SegmentDistance(U,V,P[i],P[j]));
                }
                float C{}, A{};
                if (Inside && Edge<1.4f) { C=238.f; A=1.f; }
                else if (Inside) { C=215.f-95.f*std::clamp((U+V)/33.f,0.f,1.f); A=1.f; }
                else if (Edge<1.3f) { C=24.f; A=.75f; }
                R+=C*A; G+=C*A; B+=(C+6.f)*A; Alpha+=A;
            }
            const float Div=Alpha>0.f?Alpha:1.f;
            auto Byte=[](float Value) { return DWORD(std::clamp(Value,0.f,255.f)+.5f); };
            Pixels[y*N+x]=Byte(Alpha/(Samples*Samples)*255.f)<<24|Byte(R/Div)<<16|Byte(G/Div)<<8|Byte(B/Div);
        }
        std::vector<BYTE> Zero(size_t((N+15)/16*2)*N);
        HBITMAP Mask=CreateBitmap(N,N,1,1,Zero.data());
        ICONINFO Icon{FALSE,0,0,Mask,Color};
        HCURSOR Handle=Mask ? CreateIconIndirect(&Icon) : nullptr;
        if (Mask) DeleteObject(Mask);
        DeleteObject(Color);
        return Handle;
    }

    // A hardware cursor stays at the sampled pixel even between camera frames.
    HCURSOR Arrow() {
        struct Shape {
            HCURSOR Handle{};
            Shape() {
                Handle=CreateArrow();
                if (!Handle) Handle=CreateTriangle();
            }
            ~Shape() { if (Handle) DestroyCursor(Handle); }
        };
        static Shape Cursor;
        return Cursor.Handle;
    }

    // Fully transparent cursor. FMouseCapture re-applies the Macaw.AbsolutePointer handle every PIE frame,
    // so hiding must be a real handle stored there rather than SetCursor(nullptr), or the two fight and flicker.
    HCURSOR Blank() {
        struct Shape {
            HCURSOR Handle{};
            Shape() {
                BYTE Mask[128], Fill[128]{};
                memset(Mask,0xff,sizeof Mask);
                Handle=CreateCursor(GetModuleHandle(nullptr),0,0,32,32,Mask,Fill);
            }
            ~Shape() { if (Handle) DestroyCursor(Handle); }
        };
        static Shape Cursor;
        return Cursor.Handle;
    }

    // The pad aims with the stick, so the hammer cursor hides until the mouse moves or a hammer key is used.
    bool PadHidden{};
    HCURSOR Shown() { return PadHidden && Blank() ? Blank() : Arrow(); }

    HWND PointerWindow{};
    const GA_HunterStance* Owner{};
    bool Embedded{};
    HCURSOR Previous{};
    LRESULT CALLBACK PointerProc(HWND Window, UINT Msg, WPARAM W, LPARAM L, UINT_PTR, DWORD_PTR) {
        if (Msg==WM_SETCURSOR && LOWORD(L)==HTCLIENT && GetFocus()==Window && (!Embedded || GetCapture()==Window)) {
            SetCursor(Shown());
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
            if (!Arrow() || !SetWindowSubclass(Window,PointerProc,1,0)) return false;
            Owner=&C;
            PointerWindow=Window;
            Embedded=PIE;
            Previous=GetCursor();
        }
        // FMouseCapture reads this property as the absolute-pointer flag and applies it as the cursor.
        SetPropW(Window,L"Macaw.AbsolutePointer",Shown());
        SetCursor(Shown());
        return true;
    }
}

void FHunterInput::ReleasePointer(const GA_HunterStance* C) {
    if (!Owner || Owner!=C) return;
    RemoveWindowSubclass(PointerWindow,PointerProc,1);
    RemovePropW(PointerWindow,L"Macaw.AbsolutePointer");
    if (HCURSOR Now=GetCursor(); Now==Arrow() || (Now && Now==Blank())) SetCursor(Previous);
    PadHidden=false;
    PointerWindow=nullptr;
    Owner=nullptr;
}

FHunterInput::Pad FHunterInput::Sample(const Core::FInput& Input, bool Enabled) {
    const Pad& P = Input.Pad;
    Enabled = Enabled && P.Connected && Input.IsFocused() &&
        !Input.LostFocusThisFrame() && Input.IsGameInputEnabled();
    if (!Enabled || Frame+1 != Input.PadFrame) {
        Armed = false;
        if (UsingPad) ClearClick();
        UsingPad = false;
    }
    Frame = Input.PadFrame;
    if (!Armed) {
        Held = Pressed = Released = 0;
        Armed = Enabled && !P.Buttons && !P.Move.x && !P.Move.y && !P.Look.x && !P.Look.y;
        return {};
    }
    Pressed = P.Buttons & ~Held;
    Released = Held & ~P.Buttons;
    Held = P.Buttons;
    return P;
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
    if (C.Hammer) { Pointer(C,Input,Direction); return; }
    using Key = Core::EKey;
    bool KeyboardPress = false;
    for (const auto& Bind : CombatBindings) KeyboardPress |= Input.WasPressed(Bind.Key,Route);
    const bool PadPress = (Pressed & (Pad::North|Pad::South|Pad::East|Pad::RT)) ||
        ((Pressed & Pad::LT) && (Held & Pad::North));
    const bool NextPad = !KeyboardPress && (PadPress || UsingPad);
    if (NextPad != UsingPad) ClearClick();
    UsingPad = NextPad;
    auto Bit = [](Key K) -> unsigned {
        switch (K) {
        case Key::MouseLeft: return Pad::North;
        case Key::MouseRight: return Pad::East;
        case Key::MouseX1: return Pad::RT;
        case Key::Space: return Pad::South;
        default: return 0;
        }
    };
    auto Press = [&](Key K) { return UsingPad ? bool(Pressed & Bit(K)) : Input.WasPressed(K,Route); };
    auto HeldKey = [&](Key K) { return UsingPad ? bool(Held & Bit(K)) : Input.IsDown(K,Route); };
    auto Up = [&](Key K) { return UsingPad ? bool(Released & Bit(K)) : Input.WasReleased(K,Route); };
    auto Down = [&](Key K) { return HeldKey(K) || Press(K); };
    auto Pair = [&](Key X, Key Y) { return Down(X) && Down(Y) && (Press(X) || Press(Y)); };
    A Chord = A::None;
    if (UsingPad && (Held & Pad::LT) && (Held & Pad::North) &&
        ((Pressed & Pad::North) || ((Pressed & Pad::LT) && PendingClick.Action == A::Primary))) Chord = A::Kick;
    else if (Attack(C.Move) && Pair(Key::MouseX1,Key::Space)) Chord = A::Special;
    else if (Attack(C.Move) && Pair(Key::MouseX1,Key::MouseRight)) Chord = A::Counter;
    else if ((!C.Active || Attack(C.Move)) && Pair(Key::MouseLeft,Key::MouseRight)) Chord = A::Fade;
    if (Chord != A::None && !Press(Key::B) && !Press(Key::I)) {
        PendingClick = {};
        C.Action(Chord,ECombatEdge::Press,Direction);
        return;
    }
    // Allow adjacent-frame clicks to form a chord before committing a single.
    // Pads only wait for the next frame: the chord check above already ran on it.
    // Draw counters are always immediate. Never carry a click across a move.
    float Now = C.Player->GetWorld()->GetTimeSeconds();
    if (PendingClick.Action != A::None &&
        (UsingPad || !Down(PendingClick.Key) || Now-ClickAt >= .055f)) {
        auto Pending = PendingClick.Action;
        PendingClick = {};
        if (!Press(Key::B) && !Press(Key::I)) C.Action(Pending,ECombatEdge::Press,ClickDirection);
    }
    bool Consumed = false;
    for (auto Bind : CombatBindings) {
        if (Press(Bind.Key)) {
            if (!Consumed) {
                bool Wait = ((Bind.Key==Key::MouseLeft || Bind.Key==Key::MouseRight) && (!C.Active || Attack(C.Move))) ||
                    ((Bind.Key==Key::MouseX1 || Bind.Key==Key::Space) && Attack(C.Move));
                if (Wait && HeldKey(Bind.Key) && !C.Blocked()) {
                    PendingClick = Bind;
                    ClickAt = Now;
                    ClickDirection = Direction;
                } else C.Action(Bind.Action,ECombatEdge::Press,Direction);
            }
            if (Bind.Action != A::QuickSheath && Bind.Action != A::Face) Consumed = true;
        } else if (HeldKey(Bind.Key)) C.Action(Bind.Action,ECombatEdge::Hold,Direction);
        if (Up(Bind.Key)) C.Action(Bind.Action,ECombatEdge::Release,Direction);
    }
}
void FHunterInput::Pointer(GA_HunterStance& C, const Core::FInput& Input, FVector Stick) {
    using K=Core::EKey;
    constexpr auto Route=Core::EInputRoute::Game;
    auto Press=[&](K Key){ return Input.WasPressed(Key,Route); };
    if (!C.Blocked() && Press(K::B)) { C.Action(A::Equip,ECombatEdge::Press,{}); return; }
    auto* Camera=C.Player->GetWorld()->GetActiveCamera();
    FVector2 Pixel{}, Size{};
    const bool Sample=SamplePointer(C,C.Player->GetWorld()->GetWorldType()!=EWorldType::Game,Pixel,Size);
    if (!Sample && GetFocus()!=PointerWindow) ReleasePointer(&C);
    if (C.Blocked()) return;

    // Pad: left stick walks and aims. The mouse takes over again when the cursor moves or a hammer key is used.
    const bool StickMove=Stick.LengthSquared()>.0004f;
    const bool PadPress=(Pressed & (Pad::North|Pad::South|Pad::East|Pad::RT)) || StickMove;
    const bool MousePress=Press(K::MouseRight) || Press(K::Q) || Press(K::W) || Press(K::E) || Press(K::Space);
    const bool MouseMoved=Sample && HavePixel && (Pixel.x!=LastPixel.x || Pixel.y!=LastPixel.y);
    if (Sample) { LastPixel=Pixel; HavePixel=true; }
    if (MousePress || MouseMoved) PadAim=false;
    else if (PadPress) PadAim=true;
    if (Owner==&C && PadHidden!=PadAim) {
        PadHidden=PadAim;
        SetPropW(PointerWindow,L"Macaw.AbsolutePointer",Shown());
        SetCursor(Shown());
    }

    bool Valid=false;
    FSceneView View;
    FRay Ray;
    if (!PadAim && Sample && Camera && Camera->GetCameraView(Size,View) &&
        View.Deproject(Pixel,Ray) && Ray.mDirection.z<-.04f) {
        auto Origin=C.Player->GetActorLocation();
        float Z=Origin.z-C.Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
        float Distance=(Z-Ray.mOrigin.z)/Ray.mDirection.z;
        auto Pos=Ray.mOrigin+Ray.mDirection*Distance;
        Valid=Distance>0 && std::isfinite(Pos.x) && std::isfinite(Pos.y);
        if (Valid) C.Point(Pos,false);
    }
    if (PadAim) {
        // Stick direction, or the current facing when the stick is neutral.
        FVector Aim=StickMove ? Stick : C.Player->GetActorTransform().mRotation.ForwardVector();
        Aim.z=0;
        if (Aim.LengthSquared()>1e-6f) C.Cursor=Aim.Normalized()*1.8f;
    }

    if (StickMove) C.Following=false;
    if (Press(K::Space) || (Pressed & Pad::South)) {
        C.Action(A::Evade,ECombatEdge::Press,C.Cursor);
        // If stamina blocked the dash, still process a simultaneous W release.
        if (!C.Active || !C.ChargeLevel()) return;
    }
    const bool PadSpin=Held & Pad::East, PadCharge=Held & Pad::RT;
    const bool KeySpin=Input.IsDown(K::E,Route) && !Input.WasReleased(K::E,Route);
    const bool KeyCharge=Input.IsDown(K::W,Route);
    C.HandlePointer({Valid && Press(K::MouseRight), Input.IsDown(K::Q,Route) || (Held & Pad::North),
        Press(K::E) || (Pressed & Pad::East), !KeySpin && !PadSpin,
        Press(K::W) || (Pressed & Pad::RT), KeyCharge || PadCharge,
        (Input.WasReleased(K::W,Route) && !PadCharge) || ((Released & Pad::RT) && !KeyCharge),
        Press(K::Q) || (Pressed & Pad::North)});

    // Walk with the stick when idle or charging. Attacks keep running and only take the new aim.
    if (StickMove && !C.Locked() && !C.Blocked() && !C.Whirlwind && (!C.Active || C.Move==Charging)) {
        const float Scale=std::min(1.f,Stick.Length());
        C.Player->AddMovementInput(Stick.Normalized(),Scale);
    }
}
}
