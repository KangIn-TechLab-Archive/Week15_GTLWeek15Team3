/**
 * @file Window.cpp
 * @brief Win32 창과 메시지 루프를 관리합니다.
 * @ingroup Platform
 */

#include "Platform/Window.h"
#include "Platform/WindowResources.h"
#include "FMouseCapture.h"
#include "Core/Base/ErrorHandler.h"

#include <windowsx.h>
#include <dwmapi.h>
#include <Xinput.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#undef IsMinimized
#undef IsMaximized

#pragma comment(lib, "Xinput.lib")

namespace Platform {

    /**
     * @brief 이 파일에서 사용하는 내부 보조 기능과 상태를 묶습니다.
     */
    namespace {

        FVector2 Stick(SHORT X, SHORT Y, float Dead) {
            const float Length = sqrtf(float(X)*X + float(Y)*Y);
            if (Length <= Dead) return {};
            const float Scale = ((Length >= 32767.f) ? 1.f : (Length-Dead)/(32767.f-Dead))/Length;
            return {X*Scale, Y*Scale};
        }

        // Sony DualShock 4 (1세대 · 2세대 · USB 동글). XInput 드라이버가 없으므로 HID 리포트를 직접 읽습니다.
        bool IsDualShock4(HANDLE Device) {
            RID_DEVICE_INFO Info{};
            Info.cbSize = sizeof(Info);
            UINT Size = sizeof(Info);
            if (GetRawInputDeviceInfoW(Device, RIDI_DEVICEINFO, &Info, &Size) == static_cast<UINT>(-1) || Info.dwType != RIM_TYPEHID) return false;
            const DWORD Product = Info.hid.dwProductId;
            return Info.hid.dwVendorId == 0x054C && (Product == 0x05C4 || Product == 0x09CC || Product == 0x0BA0);
        }

        SHORT Ds4Axis(BYTE Value, bool Invert) {
            const int Centered = (Invert ? 128 - int(Value) : int(Value) - 128) * 258;
            return static_cast<SHORT>(std::clamp(Centered, -32768, 32767));
        }

        /**
         * @brief DS4 입력 리포트를 XInput 버튼·축으로 바꿉니다. USB·Bluetooth 기본 0x01과 Bluetooth 확장 0x11을 지원합니다.
         */
        template <class FPadState>
        bool ParseDualShock4(const BYTE* Report, DWORD Size, FPadState& Out) {
            DWORD O{};
            if (Size >= 10 && Report[0] == 0x01) O = 1;
            else if (Size >= 12 && Report[0] == 0x11) O = 3;
            else return false;
            const BYTE Face = Report[O+4], Shoulder = Report[O+5], Hat = Face & 0x0F;
            WORD B{};
            if (Hat == 7 || Hat == 0 || Hat == 1) B |= XINPUT_GAMEPAD_DPAD_UP;
            if (Hat >= 1 && Hat <= 3) B |= XINPUT_GAMEPAD_DPAD_RIGHT;
            if (Hat >= 3 && Hat <= 5) B |= XINPUT_GAMEPAD_DPAD_DOWN;
            if (Hat >= 5 && Hat <= 7) B |= XINPUT_GAMEPAD_DPAD_LEFT;
            if (Face & 0x10) B |= XINPUT_GAMEPAD_X;  // □
            if (Face & 0x20) B |= XINPUT_GAMEPAD_A;  // ×
            if (Face & 0x40) B |= XINPUT_GAMEPAD_B;  // ○
            if (Face & 0x80) B |= XINPUT_GAMEPAD_Y;  // △
            if (Shoulder & 0x01) B |= XINPUT_GAMEPAD_LEFT_SHOULDER;
            if (Shoulder & 0x02) B |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
            if (Shoulder & 0x10) B |= XINPUT_GAMEPAD_BACK;
            if (Shoulder & 0x20) B |= XINPUT_GAMEPAD_START;
            if (Shoulder & 0x40) B |= XINPUT_GAMEPAD_LEFT_THUMB;
            if (Shoulder & 0x80) B |= XINPUT_GAMEPAD_RIGHT_THUMB;
            Out.Buttons = B;
            Out.LX = Ds4Axis(Report[O], false);
            Out.LY = Ds4Axis(Report[O+1], true);
            Out.RX = Ds4Axis(Report[O+2], false);
            Out.RY = Ds4Axis(Report[O+3], true);
            Out.LeftTrigger = Report[O+7];
            Out.RightTrigger = Report[O+8];
            return true;
        }

        /**
         * @brief 연결된 XInput 패드 하나를 읽습니다. 게임 중 연결된 패드가 0번이 아닌 슬롯을 받아도 잡도록 마지막 슬롯을 먼저 보고, 없으면 0~3번을 찾습니다.
         */
        bool ReadXInput(XINPUT_STATE& State) {
            static DWORD Slot{};
            static ULONGLONG NextScan{};
            if (XInputGetState(Slot, &State) == ERROR_SUCCESS) return true;
            // 빈 슬롯 조회는 느리므로 다른 슬롯은 0.5초마다만 찾습니다.
            const ULONGLONG Now = GetTickCount64();
            if (Now < NextScan) return false;
            NextScan = Now + 500;
            for (DWORD Index = 0; Index < XUSER_MAX_COUNT; ++Index) {
                if (Index != Slot && XInputGetState(Index, &State) == ERROR_SUCCESS) {
                    Slot = Index;
                    return true;
                }
            }
            State = {};
            return false;
        }

        template <class FPadState>
        void PollGamepad(Core::FInput& Input, bool& NeedsRelease, const FPadState& Hid) {
            ++Input.PadFrame;
            Input.Pad = {};
            if (!Input.IsFocused() || Input.LostFocusThisFrame()) {
                NeedsRelease = true;
                return;
            }

            XINPUT_STATE State{};
            using P = Core::FInput::FPad;
            auto& Pad = Input.Pad;
            Pad.Connected = ReadXInput(State);
            // XInput 패드가 우선이고, 없을 때만 최근 0.5초 안에 리포트를 보낸 DS4를 씁니다.
            if (!Pad.Connected && Hid.Device != nullptr && GetTickCount64() - Hid.Time < 500) {
                Pad.Connected = true;
                Pad.PlayStation = true;
                auto& H = State.Gamepad;
                H.wButtons = Hid.Buttons;
                H.bLeftTrigger = Hid.LeftTrigger;
                H.bRightTrigger = Hid.RightTrigger;
                H.sThumbLX = Hid.LX; H.sThumbLY = Hid.LY;
                H.sThumbRX = Hid.RX; H.sThumbRY = Hid.RY;
            }
            const auto& G = State.Gamepad;
            const WORD Buttons = Pad.Connected ? G.wButtons : 0;
            if (Pad.Connected) {
                Pad.Move = Stick(G.sThumbLX,G.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
                Pad.Look = Stick(G.sThumbRX,G.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
                if (Buttons & XINPUT_GAMEPAD_A) Pad.Buttons |= P::South;
                if (Buttons & XINPUT_GAMEPAD_B) Pad.Buttons |= P::East;
                if (Buttons & XINPUT_GAMEPAD_X) Pad.Buttons |= P::West;
                if (Buttons & XINPUT_GAMEPAD_Y) Pad.Buttons |= P::North;
                if (G.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) Pad.Buttons |= P::LT;
                if (G.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) Pad.Buttons |= P::RT;
                if (Buttons & XINPUT_GAMEPAD_RIGHT_SHOULDER) Pad.Buttons |= P::RB;
                if (Buttons & XINPUT_GAMEPAD_RIGHT_THUMB) Pad.Buttons |= P::RS;
            }
            Input.CommitPad(Buttons != 0);
            using Core::EKey;
            // 메뉴 위·아래는 십자키 또는 좌스틱. 스틱은 0.6에서 눌림, 0.35 아래로 내려와야 놓임으로 봐 경계 떨림을 막습니다.
            const bool StickUp = Pad.Move.y > (Input.IsDown(EKey::GamepadUp) ? .35f : .6f);
            const bool StickDown = Pad.Move.y < -(Input.IsDown(EKey::GamepadDown) ? .35f : .6f);
            constexpr WORD MenuMask{XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN};
            if (NeedsRelease && ((Buttons & MenuMask) != 0 || StickUp || StickDown)) return;
            NeedsRelease = false;

            Input.SetKey(EKey::GamepadA, (Buttons & XINPUT_GAMEPAD_A) != 0);
            Input.SetKey(EKey::GamepadB, (Buttons & XINPUT_GAMEPAD_B) != 0);
            Input.SetKey(EKey::GamepadUp, (Buttons & XINPUT_GAMEPAD_DPAD_UP) != 0 || StickUp);
            Input.SetKey(EKey::GamepadDown, (Buttons & XINPUT_GAMEPAD_DPAD_DOWN) != 0 || StickDown);
            Input.SetKey(EKey::GamepadStart, (Buttons & XINPUT_GAMEPAD_START) != 0);
        }

        /**
         * @brief 마우스 버튼 하나라도 눌렸는지 검사합니다.
         * @param[in] Input 키·마우스 상태를 조회할 공통 입력입니다.
         * @return 마우스 버튼 하나라도 눌렸으면 true입니다.
         */
        bool IsMouseDown(const Core::FInput& Input) {
            using Core::EKey;

            return Input.IsDown(EKey::MouseLeft) || Input.IsDown(EKey::MouseRight) || Input.IsDown(EKey::MouseMiddle) || Input.IsDown(EKey::MouseX1) || Input.IsDown(EKey::MouseX2);
        }

        /**
         * @brief Win32 마우스 메시지에서 버튼의 공통 키 코드를 구합니다.
         * @param[in] Message 처리할 Win32 메시지 코드입니다.
         * @param[in] WParam Win32 메시지의 키 코드·부가 값입니다.
         * @return 버튼에 대응하는 공통 키이며 없으면 EKey::None입니다.
         */
        Core::EKey GetMouseKey(UINT Message, WPARAM WParam) {
            using Core::EKey;

            switch (Message) {
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_LBUTTONDBLCLK:
                return EKey::MouseLeft;
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
            case WM_RBUTTONDBLCLK:
                return EKey::MouseRight;
            case WM_MBUTTONDOWN:
            case WM_MBUTTONUP:
            case WM_MBUTTONDBLCLK:
                return EKey::MouseMiddle;
            case WM_XBUTTONDOWN:
            case WM_XBUTTONUP:
            case WM_XBUTTONDBLCLK:
                return GET_XBUTTON_WPARAM(WParam) == XBUTTON1 ? EKey::MouseX1 : EKey::MouseX2;
            default:
                return EKey::None;
            }
        }

        /**
         * @brief Win32 키 메시지를 공통 키와 좌우 보조키 상태에 반영합니다.
         * @param[in] Input 키·마우스 상태를 조회할 공통 입력입니다.
         * @param[in] WParam Win32 메시지의 키 코드·부가 값입니다.
         * @param[in] LParam Win32 메시지의 추가 상태·좌표 정보입니다.
         * @param[in] Down 누름 상태이면 true, 해제이면 false입니다.
         */
        void SetKeyboardKey(Core::FInput& Input, WPARAM WParam, LPARAM LParam, bool Down) {
            using Core::EKey;

            if (WParam > 0xFF || (Down && (LParam & (1LL << 30)) != 0)) {
                return;
            }

            const bool Extended{(LParam & (1LL << 24)) != 0};

            switch (WParam) {
            case VK_SHIFT:
                Input.SetKey(static_cast<EKey>(MapVirtualKeyW((static_cast<UINT>(LParam) >> 16) & 0xFF, MAPVK_VSC_TO_VK_EX)), Down);
                Input.SetKey(EKey::Shift, Input.IsDown(EKey::LeftShift) || Input.IsDown(EKey::RightShift));

                break;
            case VK_CONTROL:
                Input.SetKey(Extended ? EKey::RightControl : EKey::LeftControl, Down);
                Input.SetKey(EKey::Control, Input.IsDown(EKey::LeftControl) || Input.IsDown(EKey::RightControl));

                break;
            case VK_MENU:
                Input.SetKey(Extended ? EKey::RightAlt : EKey::LeftAlt, Down);
                Input.SetKey(EKey::Alt, Input.IsDown(EKey::LeftAlt) || Input.IsDown(EKey::RightAlt));

                break;
            default:
                Input.SetKey(static_cast<EKey>(WParam), Down);

                break;
            }
        }

    }

    /**
     * @brief FWindowsApplication의 초기 상태와 전달받은 의존성을 구성합니다.
     */
    Platform::FWindowsApplication::FWindowsApplication() = default;

    /**
     * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
     */
    Platform::FWindowsApplication::~FWindowsApplication() {
        Shutdown();
    }

    /**
     * @brief 지정한 제목과 클라이언트 크기로 Win32 창을 생성합니다.
     */
    bool Platform::FWindowsApplication::Create(const wchar_t* Title, Uint32 Width, Uint32 Height, bool Visible) {
        if (mWindow != nullptr) {
            Core::ErrorHandler::Fatal("Window", "The application window already exists");
        }

        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

        const HINSTANCE Instance{GetModuleHandleW(nullptr)};

        WNDCLASSEXW Class{};
        Class.cbSize = sizeof(Class);
        Class.style = CS_HREDRAW | CS_VREDRAW;
        Class.lpfnWndProc = &WindowProcedure;
        Class.hInstance = Instance;
        Class.hIcon = static_cast<HICON>(LoadImageW(Instance, MAKEINTRESOURCEW(MacawIconResource), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED));
        Class.hIconSm = static_cast<HICON>(LoadImageW(Instance, MAKEINTRESOURCEW(MacawIconResource), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
        Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        Class.lpszClassName = L"MacawWindow";

        if (RegisterClassExW(&Class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            Core::ErrorHandler::ReportWin32(GetLastError(), "Window", "Window class registration failed", Core::ErrorHandler::EErrorLevel::Critical);
        }

        RECT Rectangle{0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height)};

        AdjustWindowRectEx(&Rectangle, WS_OVERLAPPEDWINDOW, false, 0);

        mWindow = CreateWindowExW(0, Class.lpszClassName, Title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, Rectangle.right - Rectangle.left, Rectangle.bottom - Rectangle.top, nullptr, nullptr, Instance, this);

        if (mWindow == nullptr) {
            Core::ErrorHandler::ReportWin32(GetLastError(), "Window", "Window creation failed", Core::ErrorHandler::EErrorLevel::Critical);
            Core::ErrorHandler::Fatal("Window", "Window creation failed");
        }

        SendMessageW(mWindow, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(Class.hIcon));
        SendMessageW(mWindow, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(Class.hIconSm));

        RECT Client{};

        GetClientRect(mWindow, &Client);

        mWidth = static_cast<Uint32>(Client.right);
        mHeight = static_cast<Uint32>(Client.bottom);

        mRunning = true;

        // HID 게임패드(Generic Desktop · Game Pad)를 포커스 중에만 받습니다. 마우스 Raw Input 등록과 독립입니다.
        const RAWINPUTDEVICE Gamepad{0x01, 0x05, RIDEV_DEVNOTIFY, mWindow};
        RegisterRawInputDevices(&Gamepad, 1, sizeof(Gamepad));

        if (Visible) {
            ShowWindow(mWindow, SW_SHOWDEFAULT);
            UpdateWindow(mWindow);
        }

        return true;
    }

    void Platform::FWindowsApplication::SetQuitOnClose(bool QuitOnClose) {
        mQuitOnClose = QuitOnClose;
    }

    void FWindowsApplication::ReadHidPad(LPARAM Handle) {
        UINT Size{};
        const auto Raw = reinterpret_cast<HRAWINPUT>(Handle);
        if (GetRawInputData(Raw, RID_INPUT, nullptr, &Size, sizeof(RAWINPUTHEADER)) != 0 || Size < sizeof(RAWINPUTHEADER)) return;
        std::vector<BYTE> Buffer(Size);
        if (GetRawInputData(Raw, RID_INPUT, Buffer.data(), &Size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)) return;
        const auto* Data = reinterpret_cast<const RAWINPUT*>(Buffer.data());
        if (Data->header.dwType != RIM_TYPEHID || Data->data.hid.dwCount == 0 || Data->data.hid.dwSizeHid == 0) return;

        HANDLE Device = Data->header.hDevice;
        if (Device != mHidPad.Checked) {
            mHidPad.Checked = Device;
            mHidPad.CheckedMatch = IsDualShock4(Device);
        }
        if (!mHidPad.CheckedMatch) return;
        // 두 대 이상이면 먼저 입력을 보낸 DS4 하나만 씁니다.
        if (mHidPad.Device != nullptr && mHidPad.Device != Device && GetTickCount64() - mHidPad.Time < 500) return;

        const DWORD ReportSize = Data->data.hid.dwSizeHid;
        const BYTE* Last = Data->data.hid.bRawData + ReportSize * (Data->data.hid.dwCount - 1);
        if (ParseDualShock4(Last, ReportSize, mHidPad)) {
            mHidPad.Device = Device;
            mHidPad.Time = GetTickCount64();
        }
    }

    /**
     * @brief 대기 중인 Windows 메시지를 처리하고 실행 지속 여부를 반환합니다.
     */
    bool Platform::FWindowsApplication::PumpMessages() {
        mInput.BeginFrame();

        MSG Message{};

        while (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE)) {
            if (Message.message == WM_QUIT) {
                mRunning = false;

                break;
            }

            TranslateMessage(&Message);
            DispatchMessageW(&Message);
        }

        if (mRunning) PollGamepad(mInput, mGamepadNeedsRelease, mHidPad);
        return mRunning;
    }

    /**
     * @brief 종속 객체를 역순으로 정리하고 여러 번 호출해도 안전한 종료 상태로 만듭니다.
     */
    void Platform::FWindowsApplication::Shutdown() {
        ReleaseMouseCapture();
        mMouseCapture.reset();
        mMessageHandler = {};

        if (mWindow != nullptr && IsWindow(mWindow)) {
            DestroyWindow(mWindow);
        }

        mWindow = nullptr;
        mRunning = false;
        mPresentationPending = false;
        mCustomTitleBar = false;
        mTitleBarDragBounds = {};
        mMinimumWidth = 0;
        mMinimumHeight = 0;
        mInput = {};
        mGamepadNeedsRelease = true;
        mHidPad = {};
        mFullscreen = false;
        mFullscreenToggle = false;
        mWindowedStyle = 0;
        mWindowedPlacement = {};
    }

    bool FWindowsApplication::CaptureMouse(const RECT& Bounds) {
        if (!mInput.IsFocused()) {
            ReleaseMouseCapture();
            return false;
        }
        if (mMouseCapture == nullptr) {
            mMouseCapture = std::make_unique<FMouseCapture>();
        }
        return mMouseCapture->Capture(mWindow, Bounds);
    }

    void FWindowsApplication::ReleaseMouseCapture() {
        if (mMouseCapture != nullptr) {
            mMouseCapture->Release();
        }
    }

    bool FWindowsApplication::IsMouseCaptured() const {
        return mMouseCapture != nullptr && mMouseCapture->IsCaptured();
    }

    void FWindowsApplication::Show() {
        if (IsRunning()) {
            ShowWindow(mWindow, SW_SHOW);
        }
    }

    void FWindowsApplication::Hide() {
        if (IsRunning()) {
            ShowWindow(mWindow, SW_HIDE);
        }
    }

    void FWindowsApplication::Restore() {
        if (IsRunning()) {
            ShowWindow(mWindow, SW_RESTORE);
        }
    }

    void FWindowsApplication::Minimize() {
        if (IsRunning()) {
            ShowWindow(mWindow, SW_MINIMIZE);
        }
    }

    void FWindowsApplication::Maximize() {
        if (IsRunning()) {
            ShowWindow(mWindow, SW_SHOWMAXIMIZED);
        }
    }

    void FWindowsApplication::Activate() {
        if (IsRunning() && !mPresentationPending) {
            SetForegroundWindow(mWindow);
            SetFocus(mWindow);
        }
    }

    void FWindowsApplication::SetTitle(std::wstring_view Title) {
        const std::wstring Text{Title};

        if (IsRunning()) {
            SetWindowTextW(mWindow, Text.c_str());
        }
    }

    void FWindowsApplication::SetDarkMode(bool Enabled) {
        const BOOL Dark{Enabled};

        if (IsRunning()) {
            DwmSetWindowAttribute(mWindow, DWMWA_USE_IMMERSIVE_DARK_MODE, &Dark, sizeof(Dark));
        }
    }

    void FWindowsApplication::SetCustomTitleBar(bool Enabled) {
        if (mCustomTitleBar == Enabled) {
            return;
        }

        mCustomTitleBar = Enabled;
        mTitleBarDragBounds = {};

        if (IsRunning()) {
            SetWindowPos(mWindow, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }

    void FWindowsApplication::SetTitleBarDragBounds(const RECT& Bounds) {
        mTitleBarDragBounds = Bounds;
    }

    void FWindowsApplication::SetCenteredClientSize(Uint32 Width, Uint32 Height) {
        if (!IsRunning() || Width == 0 || Height == 0) {
            return;
        }

        const UINT Dpi{GetDpiForWindow(mWindow)};
        const float Scale{static_cast<float>(Dpi) / 96.0f};
        const HMONITOR Monitor{MonitorFromWindow(mWindow, MONITOR_DEFAULTTONEAREST)};
        MONITORINFO Info{};
        Info.cbSize = sizeof(Info);

        if (!GetMonitorInfoW(Monitor, &Info)) {
            return;
        }

        RECT Bounds{0, 0, static_cast<LONG>(std::lround(Width * Scale)), static_cast<LONG>(std::lround(Height * Scale))};
        if (!mCustomTitleBar) {
            AdjustWindowRectExForDpi(&Bounds, static_cast<DWORD>(GetWindowLongPtrW(mWindow, GWL_STYLE)), false, static_cast<DWORD>(GetWindowLongPtrW(mWindow, GWL_EXSTYLE)), Dpi);
        }
        const LONG WindowWidth{std::min(Bounds.right - Bounds.left, Info.rcWork.right - Info.rcWork.left)};
        const LONG WindowHeight{std::min(Bounds.bottom - Bounds.top, Info.rcWork.bottom - Info.rcWork.top)};
        SetWindowPos(mWindow, nullptr, Info.rcWork.left + (Info.rcWork.right - Info.rcWork.left - WindowWidth) / 2, Info.rcWork.top + (Info.rcWork.bottom - Info.rcWork.top - WindowHeight) / 2, WindowWidth, WindowHeight, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    void FWindowsApplication::SetMinimumClientSize(Uint32 Width, Uint32 Height) {
        mMinimumWidth = Width;
        mMinimumHeight = Height;
    }

    bool FWindowsApplication::BeginPresentation() {
        if (!IsRunning()) {
            return false;
        }

        if (mPresentationPending) {
            return true;
        }

        const BOOL Cloaked{true};

        if (FAILED(DwmSetWindowAttribute(mWindow, DWMWA_CLOAK, &Cloaked, sizeof(Cloaked)))) {
            return false;
        }

        mPresentationPending = true;
        Hide();

        return true;
    }

    bool FWindowsApplication::RevealAfterFrame(const FFramePresenter& Presenter) {
        if (!IsRunning() || !mPresentationPending || !Presenter || IsIconic(mWindow)) {
            return false;
        }

        const HWND Window{mWindow};
        Show();
        RECT Before{};

        if (!GetClientRect(mWindow, &Before) || Before.right == 0 || Before.bottom == 0) {
            return false;
        }

        if (!Presenter() || !IsRunning() || mWindow != Window || !mPresentationPending || IsIconic(mWindow) || !IsWindowVisible(mWindow)) {
            return false;
        }

        RECT After{};

        if (!GetClientRect(mWindow, &After) || !EqualRect(&Before, &After) || FAILED(DwmFlush())) {
            return false;
        }

        const BOOL Cloaked{false};

        if (FAILED(DwmSetWindowAttribute(mWindow, DWMWA_CLOAK, &Cloaked, sizeof(Cloaked)))) {
            return false;
        }

        mPresentationPending = false;
        DwmFlush();

        return true;
    }

    bool FWindowsApplication::IsPresentationPending() const {
        return mPresentationPending;
    }

    bool FWindowsApplication::IsRunning() const {
        return mRunning && mWindow != nullptr;
    }

    void FWindowsApplication::WaitForMessages(Uint32 TimeoutMilliseconds) const {
        MsgWaitForMultipleObjects(0, nullptr, false, TimeoutMilliseconds, QS_ALLINPUT);
    }

    /**
     * @brief 기본 창 처리 전에 호출할 외부 메시지 핸들러를 교체합니다.
     */
    void Platform::FWindowsApplication::SetMessageHandler(FMessageHandler Handler) {
        mMessageHandler = std::move(Handler);
    }

    /**
     * @brief 플랫폼 메시지로 갱신하는 공통 입력 상태를 반환합니다.
     */
    Core::FInput& Platform::FWindowsApplication::GetInput() {
        return mInput;
    }

    /**
     * @brief 플랫폼 메시지로 갱신하는 공통 입력 상태를 반환합니다.
     */
    const Core::FInput& Platform::FWindowsApplication::GetInput() const {
        return mInput;
    }

    /**
     * @brief 네이티브 Win32 창 핸들을 반환합니다.
     */
    HWND Platform::FWindowsApplication::GetWindowHandle() const {
        return mWindow;
    }

    /**
     * @brief 가로 픽셀 수를 반환합니다.
     */
    Uint32 Platform::FWindowsApplication::GetWidth() const {
        return mWidth;
    }

    /**
     * @brief 세로 픽셀 수를 반환합니다.
     */
    Uint32 Platform::FWindowsApplication::GetHeight() const {
        return mHeight;
    }

    /**
     * @brief 창의 클라이언트 영역이 최소화된 크기인지 검사합니다.
     */
    bool Platform::FWindowsApplication::SetFullscreen(bool Fullscreen) {
        if (mWindow == nullptr || mCustomTitleBar) {
            return false;
        }

        if (Fullscreen == mFullscreen) {
            return true;
        }

        if (Fullscreen) {
            MONITORINFO Monitor{};
            Monitor.cbSize = sizeof(Monitor);
            mWindowedPlacement.length = sizeof(mWindowedPlacement);

            if (!GetWindowPlacement(mWindow, &mWindowedPlacement) || !GetMonitorInfoW(MonitorFromWindow(mWindow, MONITOR_DEFAULTTONEAREST), &Monitor)) {
                return false;
            }

            mWindowedStyle = GetWindowLongPtrW(mWindow, GWL_STYLE);
            SetWindowLongPtrW(mWindow, GWL_STYLE, (mWindowedStyle & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW)) | WS_POPUP);

            const RECT& Bounds{Monitor.rcMonitor};
            SetWindowPos(mWindow, HWND_TOP, Bounds.left, Bounds.top, Bounds.right - Bounds.left, Bounds.bottom - Bounds.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        } else {
            SetWindowLongPtrW(mWindow, GWL_STYLE, mWindowedStyle);
            SetWindowPlacement(mWindow, &mWindowedPlacement);
            SetWindowPos(mWindow, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }

        mFullscreen = Fullscreen;

        return true;
    }

    bool Platform::FWindowsApplication::IsFullscreen() const {
        return mFullscreen;
    }

    void Platform::FWindowsApplication::SetFullscreenToggleEnabled(bool Enabled) {
        mFullscreenToggle = Enabled;
    }

    bool Platform::FWindowsApplication::IsMinimized() const {
        return mWidth == 0 || mHeight == 0;
    }

    bool FWindowsApplication::IsMaximized() const {
        return mWindow != nullptr && IsZoomed(mWindow);
    }

    LRESULT FWindowsApplication::HitTestCustomFrame(LPARAM Position) const {
        POINT Cursor{GET_X_LPARAM(Position), GET_Y_LPARAM(Position)};
        RECT Bounds{};

        if (!ScreenToClient(mWindow, &Cursor) || !GetClientRect(mWindow, &Bounds) || !PtInRect(&Bounds, Cursor)) {
            return HTNOWHERE;
        }

        if (!IsMaximized()) {
            const UINT Dpi{GetDpiForWindow(mWindow)};
            const int BorderX{GetSystemMetricsForDpi(SM_CXSIZEFRAME, Dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, Dpi)};
            const int BorderY{GetSystemMetricsForDpi(SM_CYSIZEFRAME, Dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, Dpi)};
            const bool Left{Cursor.x < BorderX};
            const bool Right{Cursor.x >= Bounds.right - BorderX};
            const bool Top{Cursor.y < BorderY};
            const bool Bottom{Cursor.y >= Bounds.bottom - BorderY};

            if (Top) {
                return Left ? HTTOPLEFT : (Right ? HTTOPRIGHT : HTTOP);
            }

            if (Bottom) {
                return Left ? HTBOTTOMLEFT : (Right ? HTBOTTOMRIGHT : HTBOTTOM);
            }

            if (Left || Right) {
                return Left ? HTLEFT : HTRIGHT;
            }
        }

        return PtInRect(&mTitleBarDragBounds, Cursor) ? HTCAPTION : HTCLIENT;
    }

    /**
     * @brief Win32 입력·포커스 메시지를 공통 입력 상태에 반영합니다.
     */
    void Platform::FWindowsApplication::ProcessInputMessage(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam) {
        const Core::EKey MouseKey{GetMouseKey(Message, WParam)};

        if (MouseKey != Core::EKey::None) {
            const bool Down{Message != WM_LBUTTONUP && Message != WM_RBUTTONUP && Message != WM_MBUTTONUP && Message != WM_XBUTTONUP};

            if (Down && GetFocus() != Window) {
                SetFocus(Window);
            }

            mInput.SetMousePosition({static_cast<float>(GET_X_LPARAM(LParam)), static_cast<float>(GET_Y_LPARAM(LParam))}, !IsMouseCaptured());
            mInput.SetKey(MouseKey, Down);

            if (Down && GetCapture() == nullptr && mInput.IsFocused()) {
                SetCapture(Window);
            } else if (!Down && GetCapture() == Window && !IsMouseDown(mInput) && !IsMouseCaptured()) {
                ReleaseCapture();
            }

            return;
        }

        switch (Message) {
        case WM_SETFOCUS:
            mInput.SetFocused(true);

            break;
        case WM_KILLFOCUS:
            ReleaseMouseCapture();
            mInput.SetFocused(false);

            if (GetCapture() == Window) {
                ReleaseCapture();
            }

            break;
        case WM_CANCELMODE:
            ReleaseMouseCapture();
            mInput.ReleaseMouse();

            break;
        case WM_CAPTURECHANGED:
            if (GetCapture() != Window) {
                ReleaseMouseCapture();
            }

            if (IsMouseDown(mInput)) {
                mInput.ReleaseMouse();
            }

            break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYUP:
            SetKeyboardKey(mInput, WParam, LParam, Message == WM_KEYDOWN || Message == WM_SYSKEYDOWN);

            break;
        case WM_MOUSEMOVE:
            mInput.SetMousePosition({static_cast<float>(GET_X_LPARAM(LParam)), static_cast<float>(GET_Y_LPARAM(LParam))}, !IsMouseCaptured());

            break;
        case WM_MOUSEWHEEL: {
            POINT Position{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};

            if (ScreenToClient(Window, &Position)) {
                mInput.SetMousePosition({static_cast<float>(Position.x), static_cast<float>(Position.y)}, !IsMouseCaptured());
            }

            if (mInput.IsFocused()) {
                mInput.AddMouseWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(WParam)) / WHEEL_DELTA);
            }

            break;
        }

        case WM_INPUT:
            if (mMouseCapture != nullptr) {
                mMouseCapture->ReadInput(LParam, mInput);
            }

            ReadHidPad(LParam);

            break;
        case WM_INPUT_DEVICE_CHANGE:
            if (WParam == GIDC_REMOVAL && reinterpret_cast<HANDLE>(LParam) == mHidPad.Device) {
                mHidPad = {};
            } else if (WParam == GIDC_ARRIVAL) {
                // 새로 연결된 장치가 이전 핸들 값을 다시 받아도 DS4인지 다시 확인합니다.
                mHidPad.Checked = nullptr;
                mHidPad.CheckedMatch = false;
            }

            break;

        default:
            break;
        }
    }

    /**
     * @brief 창 메시지를 인스턴스에 전달하고 크기 및 종료 상태를 갱신합니다.
     */
    LRESULT CALLBACK Platform::FWindowsApplication::WindowProcedure(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam) {
        auto* Application{reinterpret_cast<Platform::FWindowsApplication*>(GetWindowLongPtrW(Window, GWLP_USERDATA))};

        if (Message == WM_NCCREATE) {
            const auto* Creation{reinterpret_cast<const CREATESTRUCTW*>(LParam)};

            Application = static_cast<Platform::FWindowsApplication*>(Creation->lpCreateParams);

            SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Application));
        }

        if (Application != nullptr) {
            // Alt+Enter는 전체화면 전환에만 쓰고 Enter 입력·경고음으로 넘기지 않음
            if (Application->mFullscreenToggle && WParam == VK_RETURN && (HIWORD(LParam) & KF_ALTDOWN) != 0 &&
                (Message == WM_SYSKEYDOWN || Message == WM_SYSKEYUP || Message == WM_SYSCHAR)) {
                if (Message == WM_SYSKEYDOWN && (HIWORD(LParam) & KF_REPEAT) == 0) {
                    Application->SetFullscreen(!Application->mFullscreen);
                }

                return 0;
            }

            Application->ProcessInputMessage(Window, Message, WParam, LParam);

            if (Application->mCustomTitleBar) {
                if (Message == WM_NCCALCSIZE) {
                    auto* Bounds{WParam != 0 ? &reinterpret_cast<NCCALCSIZE_PARAMS*>(LParam)->rgrc[0] : reinterpret_cast<RECT*>(LParam)};

                    if (IsZoomed(Window)) {
                        const HMONITOR Monitor{MonitorFromRect(Bounds, MONITOR_DEFAULTTONEAREST)};
                        MONITORINFO Info{};
                        Info.cbSize = sizeof(Info);

                        RECT ClientBounds{};
                        if (GetMonitorInfoW(Monitor, &Info) && IntersectRect(&ClientBounds, Bounds, &Info.rcWork)) {
                            *Bounds = ClientBounds;
                        }
                    }

                    return 0;
                }

                if (Message == WM_NCHITTEST) {
                    return Application->HitTestCustomFrame(LParam);
                }

                if (Message == WM_DPICHANGED) {
                    const auto* Bounds{reinterpret_cast<const RECT*>(LParam)};
                    SetWindowPos(Window, nullptr, Bounds->left, Bounds->top, Bounds->right - Bounds->left, Bounds->bottom - Bounds->top, SWP_NOZORDER | SWP_NOACTIVATE);

                    return 0;
                }
            }

            if (Message == WM_INPUT) {
                return DefWindowProcW(Window, Message, WParam, LParam);
            }

            if (Message == WM_GETMINMAXINFO && (Application->mMinimumWidth != 0 || Application->mMinimumHeight != 0)) {
                auto* Info{reinterpret_cast<MINMAXINFO*>(LParam)};
                const UINT Dpi{GetDpiForWindow(Window)};
                const float Scale{static_cast<float>(Dpi) / 96.0f};
                RECT Bounds{0, 0, static_cast<LONG>(std::lround(Application->mMinimumWidth * Scale)), static_cast<LONG>(std::lround(Application->mMinimumHeight * Scale))};
                if (!Application->mCustomTitleBar) {
                    AdjustWindowRectExForDpi(&Bounds, static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_STYLE)), false, static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_EXSTYLE)), Dpi);
                }

                if (Application->mMinimumWidth != 0) {
                    Info->ptMinTrackSize.x = Bounds.right - Bounds.left;
                }

                if (Application->mMinimumHeight != 0) {
                    Info->ptMinTrackSize.y = Bounds.bottom - Bounds.top;
                }

                return 0;
            }

            if (Message == WM_SIZE) {
                Application->mWidth = WParam == SIZE_MINIMIZED ? 0 : LOWORD(LParam);
                Application->mHeight = WParam == SIZE_MINIMIZED ? 0 : HIWORD(LParam);

                if (Application->mWidth == 0 || Application->mHeight == 0) {
                    Application->ReleaseMouseCapture();
                }
            }

            if (Message == WM_WINDOWPOSCHANGED) {
                RECT Client{};

                if (IsIconic(Window)) {
                    Application->mWidth = 0;
                    Application->mHeight = 0;
                } else if (GetClientRect(Window, &Client)) {
                    Application->mWidth = static_cast<Uint32>(Client.right);
                    Application->mHeight = static_cast<Uint32>(Client.bottom);
                }
            }

            if (Message == WM_DESTROY) {
                Application->ReleaseMouseCapture();
                Application->mRunning = false;
                Application->mWindow = nullptr;
                Application->mPresentationPending = false;

                const FMessageHandler Handler{Application->mMessageHandler};

                if (Handler) {
                    Handler(Window, Message, WParam, LParam);
                }

                if (Application->mQuitOnClose) {
                    PostQuitMessage(0);
                }

                return 0;
            }

            if (Application->mMessageHandler && Application->mMessageHandler(Window, Message, WParam, LParam)) {
                return 1;
            }

            if (Message == WM_SIZE) {
                return 0;
            }

            if (Message == WM_CLOSE) {
                DestroyWindow(Window);

                return 0;
            }
        }

        return DefWindowProcW(Window, Message, WParam, LParam);
    }

}
