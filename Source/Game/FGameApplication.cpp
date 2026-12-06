/**
 * @file FGameApplication.cpp
 * @brief 내보낸 프로젝트의 시작 장면을 에디터 없이 실행하는 게임 애플리케이션입니다.
 * @ingroup Game
 */

#include "FGameApplication.h"
#include "Core/Literals/UnitLiterals.h"
#include "GameReflection.h"
#include "PhysicsRuntimeReflection.h"
#include "Core/Base/ErrorHandler.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "Core/Stats.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AHUD.h"
#include "Engine/APlayerController.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/UGameInstance.h"
#include "Engine/UI/UListBox.h"
#include "Engine/UI/UWidgetAsset.h"
#include "Engine/UI/WidgetAssets.h"
#include "Engine/FSceneLoadJob.h"
#include "Engine/FWorldContext.h"
#include "Engine/UWorld.h"

#include <algorithm>

using namespace Core::Literals;

namespace Game {

    DEFINE_LOG_CATEGORY_STATIC(LogGame, Log, All);

    namespace {
        constexpr const char* PauseMenuAsset{"UI/PauseMenu.masset"};
        constexpr const char* PauseMenuList{"PauseList"};
        constexpr const char* MenuMoveSound{"Audio/UI/MenuMove.wav"};
        // 전투 HUD와 보스 락온 표시보다 위에 그림
        constexpr Int32 PauseMenuZOrder{1 << 21};
        // 시작 로딩 화면은 메인 메뉴 화면에서 메뉴 노드만 숨겨 씀. 기준 높이는 TitleMenuInput.lua의 UI.SetDesignHeight와 같음
        constexpr const char* StartupScreenAsset{"UI/TitleMenu.masset"};
        constexpr const char* StartupHiddenNodes[]{"MenuPanel", "MainMenu"};
        constexpr float StartupDesignHeight{900.0f};
        // 시작 로딩은 움직이는 화면이 없으므로 레벨 전환(8 ms)보다 큰 예산으로 빨리 끝냄
        constexpr float StartupLoadBudgetMilliseconds{25.0f};
        enum EPauseItem : Int32 { Resume, MainMenu };

        Engine::UListBox* FindPauseList(const Engine::UWorld& World) {
            const Engine::AHUD* Hud{World.GetHUD()};

            return CoreUObject::Cast<Engine::UListBox>(Hud != nullptr ? Hud->FindWidget(PauseMenuAsset, PauseMenuList) : nullptr);
        }

        bool AnyPressed(const Core::FInput& Input, std::initializer_list<Core::EKey> Keys) {
            return std::any_of(Keys.begin(), Keys.end(), [&Input](Core::EKey Key) { return Input.WasPressed(Key); });
        }
    }

    /**
     * @brief Game 모듈의 리플렉션 타입을 등록합니다.
     */
    Game::FGameApplication::FGameApplication() {
        PhysicsRuntime::ReflectionModules::RegisterPhysicsRuntimeTypes();
        Game::ReflectionModules::RegisterGameTypes();
    }

    /**
     * @brief 메시지 처리기, 뷰포트, 엔진, 렌더러와 창을 정리합니다.
     */
    Game::FGameApplication::~FGameApplication() {
        Shutdown();
    }

    /**
     * @brief 프로젝트를 초기화하고 창이 닫히거나 월드가 정지할 때까지 프레임 루프를 실행합니다.
     */
    int Game::FGameApplication::Run(const std::filesystem::path& ProjectFile) {
        Core::FString Error{};

        MACAW_LOG(LogGame, Log, "Opening game project '{}'.", Core::FilePath::ToGenericUtf8(ProjectFile));

        if (!Initialize(ProjectFile, Error)) {
            if (mQuitDuringStartup) {
                Shutdown();

                return 0;
            }

            MACAW_LOG(LogGame, Error, "Cannot initialize game project '{}'. {}", Core::FilePath::ToGenericUtf8(ProjectFile), Error);

            return ReportFailure(Error);
        }

        mTimer.Tick();

        while (mPlatform.PumpMessages()) {
            if (mPlatform.IsMinimized()) {
                mPlatform.GetInput().SetGameInputEnabled(false);
                mPlatform.ReleaseMouseCapture();
                mTimer.Tick();
                MsgWaitForMultipleObjects(0, nullptr, false, 16, QS_ALLINPUT);

                continue;
            }

            const Core::FScopedStatFrame StatFrame{};
            const Core::FTime DeltaTime{mTimer.Tick()};

            mRenderer.BeginFrame(mPlatform.GetWidth(), mPlatform.GetHeight());

            if (!mViewport->Resize(mPlatform.GetWidth(), mPlatform.GetHeight())) {
                return ReportFailure("Cannot resize the game viewport");
            }

            mPlatform.GetInput().SetGameInputEnabled(true);
            UpdatePauseMenu();
            UpdateMouseCapture();

			Engine::UWorld* InputWorld{mEngine.GetWorld()};

            if (InputWorld != nullptr && InputWorld->GetPlayState() == Engine::EWorldPlayState::Playing) {
                mGameClient.ProcessInput(mPlatform.GetInput(), DeltaTime.GetBase());
            }

            mEngine.Tick(DeltaTime, false);

            Engine::FWorldHandle Replacement{};
            Core::FString TransitionError{};
            const bool SceneChanged{mEngine.ProcessSceneTransition(mEngine.GetWorldHandle(), Replacement, TransitionError)};

            if (SceneChanged && !mGameClient.SetWorld(Replacement)) {
                return ReportFailure("Cannot connect the new game scene");
            }

            if (!TransitionError.empty()) {
                if (SceneChanged && mEngine.GetWorld() == nullptr) {
                    return ReportFailure(TransitionError);
                }

                Core::ErrorHandler::Report("Scene transition", TransitionError, Core::ErrorHandler::EErrorLevel::Warning);
            }

			const Engine::FWorldContext* ActiveContext{mEngine.GetWorldContext(mEngine.GetWorldHandle())};
			const bool LoadingScene{ActiveContext != nullptr && ActiveContext->IsLoadingScene()};
            Engine::UWorld* World{ActiveContext != nullptr ? ActiveContext->GetWorld() : nullptr};

			// 비동기 로딩 중에는 월드가 비어 있어도 로딩 UI 출력을 계속 진행
			if (!LoadingScene) {
				if (World == nullptr || World->GetActiveCamera() == nullptr) {
					return ReportFailure("The game world has no active camera");
				}

				if (World->GetPlayState() == Engine::EWorldPlayState::Stopped) {
					break;
				}
			}

            mEngine.SynchronizeWorld();
            mViewport->Draw();

            if (!mRenderer.CopyToBackBuffer(mViewport->GetRenderTarget())) {
                return ReportFailure("Cannot display the game viewport");
            }

            mRenderer.Present();
        }

        Shutdown();

        return 0;
    }

    void Game::FGameApplication::UpdateMouseCapture() {
        // 게임 입력 모드에서는 마우스를 창 안에 가두고 원시 입력으로 시점 회전. 메뉴(UIOnly)에서는 풀어 커서로 조작
        // 로딩 중에는 컨트롤러가 없으므로 직전 상태를 유지해 전환 사이에 커서가 튀어나오지 않게 함
        const Engine::FWorldContext* Context{mEngine.GetWorldContext(mEngine.GetWorldHandle())};
        const bool Loading{Context != nullptr && Context->IsLoadingScene()};
        const Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};
        const Engine::APlayerController* Controller{World != nullptr ? World->GetFirstPlayerController() : nullptr};
        if (!Loading) {
            mWantsMouseCapture = World != nullptr && World->GetPlayState() == Engine::EWorldPlayState::Playing &&
                (Controller == nullptr || Controller->GetInputMode() == Engine::EPlayerInputMode::GameOnly);
        }

        if (!mWantsMouseCapture) {
            mPlatform.ReleaseMouseCapture();
        }

        // 패드로 플레이하는 동안 캡처 밖(메뉴·로딩)에서도 커서를 숨김. 캡처 중 숨김은 FMouseCapture가 맡음
        SetCursorHidden(!mWantsMouseCapture && mPlatform.GetInput().GetLastDevice() == Core::FInput::EDevice::Gamepad);

        if (mWantsMouseCapture) {
            const RECT Bounds{0, 0, static_cast<LONG>(mPlatform.GetWidth()), static_cast<LONG>(mPlatform.GetHeight())};
            mPlatform.CaptureMouse(Bounds);
        }
    }

    void Game::FGameApplication::UpdatePauseMenu() {
        using Core::EKey;
        const Core::FInput& Input{mPlatform.GetInput()};
        const Engine::FWorldContext* Context{mEngine.GetWorldContext(mEngine.GetWorldHandle())};
        Engine::UWorld* World{Context != nullptr && !Context->IsLoadingScene() ? Context->GetWorld() : nullptr};

        if (mPauseWorld != nullptr && mPauseWorld != World) {
            mPauseWorld = nullptr;   // 장면이 바뀌어 메뉴를 띄운 월드가 사라짐
        }

        if (mPauseWorld == nullptr) {
            // ESC·패드 Start로 열고, 타이틀·사망 화면처럼 UI 입력 모드인 곳에서는 열지 않음
            Engine::APlayerController* Controller{World != nullptr ? World->GetFirstPlayerController() : nullptr};
            if (World == nullptr || World->GetPlayState() != Engine::EWorldPlayState::Playing || Controller == nullptr ||
                Controller->GetInputMode() != Engine::EPlayerInputMode::GameOnly || !AnyPressed(Input, {EKey::Escape, EKey::GamepadStart})) {
                return;
            }

            Engine::AHUD* Hud{World->EnsureHUD()};
            if (Hud == nullptr || Hud->ShowWidgetAsset(PauseMenuAsset, PauseMenuZOrder) == nullptr) {
                MACAW_LOG(LogGame, Warning, "Cannot show the pause menu '{}'.", PauseMenuAsset);
                return;
            }

            Engine::UListBox* List{FindPauseList(*World)};
            if (List == nullptr) {
                Hud->RemoveWidgetAsset(PauseMenuAsset);
                MACAW_LOG(LogGame, Warning, "The pause menu has no '{}' list.", PauseMenuList);
                return;
            }

            List->SetItems({"재개", "메인 메뉴"});
            List->SetSelectedIndex(EPauseItem::Resume);
            Controller->SetInputMode(Engine::EPlayerInputMode::UIOnly);
            World->SetPaused(true);
            mPauseWorld = World;

            return;
        }

        // 다른 이유로 일시정지가 풀렸거나 메뉴 위젯이 사라졌으면 메뉴를 닫고 게임으로 돌아감
        Engine::UListBox* List{FindPauseList(*World)};
        if (World->GetPlayState() != Engine::EWorldPlayState::Paused || List == nullptr) {
            ClosePauseMenu(*World, true);
            return;
        }

        const auto PlayMoveSound{[World] {
            if (auto* Audio{World->GetSubsystem<Engine::UAudioSubsystem>()}) {
                Audio->PlaySound(MenuMoveSound, 0.6f);
            }
        }};

        // 조작은 TitleMenuInput.lua와 같음. ESC·패드 Start(Xbox ≡, DS4 OPTIONS)는 바로 재개
        if (AnyPressed(Input, {EKey::Escape, EKey::GamepadStart})) {
            ClosePauseMenu(*World, true);
        } else if (AnyPressed(Input, {EKey::W, EKey::Up, EKey::GamepadUp})) {
            List->SelectPrevious();
            PlayMoveSound();
        } else if (AnyPressed(Input, {EKey::S, EKey::Down, EKey::GamepadDown})) {
            List->SelectNext();
            PlayMoveSound();
        } else if (AnyPressed(Input, {EKey::Backspace, EKey::GamepadB})) {
            List->SetSelectedIndex(EPauseItem::Resume);
        } else if (AnyPressed(Input, {EKey::Space, EKey::Enter, EKey::GamepadA})) {
            const Int32 Selected{List->GetSelectedIndex()};
            List->Confirm();

            if (Selected != EPauseItem::MainMenu) {
                ClosePauseMenu(*World, true);
                return;
            }

            // 새 판 전환으로 게임 인스턴스를 새로 만들어 세션 값을 비움. 시작 맵의 TitleMenuInput.lua가 타이틀 메뉴를 다시 띄움
            Engine::FLevelTransitionRequest Request{};
            Request.mMode = Engine::ELevelTransitionMode::LoadingScreen;
            Request.mTargetScenePath = mProject.GetStartupScene();
            Request.mLoadingWidgetAssetPath = "UI/LoadingScreen.masset";
            Request.mStartNewRun = true;

            if (!World->RequestLevelTransitionWithConfig(Request)) {
                MACAW_LOG(LogGame, Warning, "Cannot return to the main menu scene '{}'.", Request.mTargetScenePath);
                return;
            }

            ClosePauseMenu(*World, false);
        }
    }

    void Game::FGameApplication::ClosePauseMenu(Engine::UWorld& World, bool Resume) {
        mPauseWorld = nullptr;

        if (Engine::AHUD* Hud{World.GetHUD()}) {
            Hud->RemoveWidgetAsset(PauseMenuAsset);
        }

        if (!Resume) {
            return;
        }

        if (Engine::APlayerController* Controller{World.GetFirstPlayerController()}) {
            Controller->SetInputMode(Engine::EPlayerInputMode::GameOnly);
        }

        World.SetPaused(false);
    }

    void Game::FGameApplication::DrawStartupScreen() {
        const Uint32 Width{mPlatform.GetWidth()};
        const Uint32 Height{mPlatform.GetHeight()};

        if (mViewport == nullptr || Width == 0 || Height == 0) {
            return;
        }

        if (mStartupScreen == nullptr) {
            Core::FString Error{};
            Asset::FAssetManager* Assets{mProject.GetAssets()};
            const Engine::UWidgetAsset* Asset{Assets != nullptr ? Engine::LoadWidgetAsset(*Assets, Core::FilePath::FromUtf8(StartupScreenAsset), Error) : nullptr};
            mStartupScreen = Asset != nullptr ? Asset->CreateUserWidget(Assets) : nullptr;

            if (mStartupScreen == nullptr) {
                MACAW_LOG(LogGame, Warning, "Cannot load the startup screen '{}'. {}", StartupScreenAsset, Error);
            } else {
                for (const char* Name : StartupHiddenNodes) {
                    if (Engine::UWidget* Node{mStartupScreen->FindWidgetByName(Name)}) {
                        Node->SetVisibility(Engine::ESlateVisibility::Collapsed);
                    }
                }
            }
        }

        mRenderer.BeginFrame(Width, Height);

        if (!mViewport->Resize(Width, Height)) {
            return;
        }

        Engine::FRenderTarget* Target{mViewport->GetRenderTarget()};
        const FVector2 Size{static_cast<float>(Width), static_cast<float>(Height)};
        mRenderer.ClearViewportRenderTarget(Target);

        if (mStartupScreen != nullptr) {
            // AHUD와 같이 기준 해상도 공간에서 배치한 뒤 화면 픽셀로 확대
            const float Scale{Size.y / StartupDesignHeight};
            Engine::FWidgetDrawList DesignList{};
            Engine::FWidgetDrawList DrawList{};
            mStartupScreen->CollectDrawCommands({0.0f, 0.0f, Size.x / Scale, Size.y / Scale}, 1.0f, 0, DesignList);

            for (const Engine::FWidgetDrawCommand& Command : DesignList.GetCommands()) {
                const Engine::FWidgetRect Rect{Command.mRect.mX * Scale, Command.mRect.mY * Scale, Command.mRect.mWidth * Scale, Command.mRect.mHeight * Scale};

                if (Command.mType == Engine::EWidgetDrawCommandType::Text) {
                    DrawList.AddText(Rect, Command.mText, Command.mFontSize * Scale, Command.mColor, Command.mHorizontalAlignment, Command.mVerticalAlignment, Command.mZOrder, Command.mFontName);
                } else if (Command.mEffect.x > 0.0f) {
                    DrawList.AddEffectRect(Rect, Command.mTexture, Command.mColor, Command.mEffect, Command.mZOrder);
                } else if (Command.mType == Engine::EWidgetDrawCommandType::TexturedRect) {
                    DrawList.AddTexturedRect(Rect, Command.mTexture, Command.mUVRect, Command.mColor, Command.mZOrder);
                } else {
                    DrawList.AddSolidRect(Rect, Command.mColor, Command.mZOrder);
                }
            }

            if (!DrawList.IsEmpty()) {
                DrawList.SortByZOrder();
                mRenderer.RenderViewportUI(Target, DrawList, Size);
            }
        }

        if (mRenderer.CopyToBackBuffer(Target)) {
            mRenderer.Present();
        }
    }

    void Game::FGameApplication::SetCursorHidden(bool Hidden) {
        if (Hidden == mCursorHidden) {
            return;
        }

        mCursorHidden = Hidden;
        // ShowCursor는 표시 카운터라 0 미만이면 숨김, 0 이상이면 보임이 될 때까지 맞춤
        if (Hidden) {
            while (ShowCursor(FALSE) >= 0) {
            }
        } else {
            while (ShowCursor(TRUE) < 0) {
            }
        }
    }

    /**
     * @brief 프로젝트를 열고 창, 렌더러, 엔진을 초기화한 뒤 시작 장면으로 게임 월드를 시작합니다.
     */
    bool Game::FGameApplication::Initialize(const std::filesystem::path& ProjectFile, Core::FString& Error) {
        if (!mProject.Open(ProjectFile, Error)) {
            return false;
        }

        const std::wstring Title{Core::FilePath::FromUtf8(mProject.GetName()).wstring()};

        // 첫 프레임을 그리기 전 빈 창이 보이지 않도록 숨긴 채 만들고, 타이틀 화면을 그린 뒤 표시
        if (!mPlatform.Create(Title.c_str(), 1280, 720, false)) {
            Error = "Cannot create the game window";

            return false;
        }

        // 빌드한 게임은 테두리 없는 전체화면으로 시작하고 Alt+Enter로 창 모드와 오감
        mPlatform.SetFullscreenToggleEnabled(true);
        mPlatform.SetFullscreen(true);

        mRenderer.SetProjectPaths(*mProject.GetAssets(), mProject.GetRootPath() / "Saved/ShaderCache", mProject.UsesForwardShading());
        mEngine.SetProject(&mProject);

        if (!mRenderer.Initialize(mPlatform.GetWindowHandle(), mPlatform.GetWidth(), mPlatform.GetHeight()) || !mEngine.Initialize(&mRenderer)) {
            Error = "Cannot initialize the game renderer or engine";

            return false;
        }

        mViewport = std::make_unique<Engine::FSceneViewport>(&mRenderer, &mGameClient);
        DrawStartupScreen();
        mPlatform.Show();
        DrawStartupScreen();

        const Core::FString& Startup{mProject.GetStartupScene()};

        MACAW_LOG(LogGame, Log, "Loading game startup scene '{}'.", Startup);

        const std::filesystem::path ScenePath{mProject.GetAssets()->ResolvePath(Core::FilePath::FromUtf8(Startup), Error)};

        if (ScenePath.empty()) {
            return false;
        }

        // 레벨 전환과 같은 점진 로더로 시작 장면을 나눠 불러옴. 파싱은 워커 스레드, 액터 생성·등록은 프레임마다 시간 예산만큼 하고
        // 그 사이 메시지를 처리하고 타이틀 화면을 다시 그려 창이 멈추거나 "응답 없음"이 되지 않게 함
        Engine::FSceneLoadJob Job{};

        if (!Job.Start(ScenePath, &mProject, mProject.GetAssets(), &mEngine.GetPhysicsRuntime(), &mEngine.GetClothingSystem(), Engine::EWorldType::Game)) {
            Error = Job.GetError();

            return false;
        }

        while (Job.IsActive()) {
            if (!mPlatform.PumpMessages()) {
                // 로딩 중 창을 닫으면 오류 없이 종료
                Job.Cancel();
                mQuitDuringStartup = true;

                return false;
            }

            Job.Step(StartupLoadBudgetMilliseconds);
            DrawStartupScreen();
        }

        if (!Job.IsReady()) {
            Error = Job.GetError().empty() ? "Cannot load the startup scene" : Job.GetError();

            return false;
        }

        std::unique_ptr<Engine::FWorldContext> Context{Job.TakeContext()};

        if (Context == nullptr || Context->GetWorld() == nullptr) {
            Error = "Cannot load the startup scene";

            return false;
        }

        if (Context->GetWorld()->GetActiveCamera() == nullptr) {
            Error = "The startup scene requires an active world camera. Set one in the editor and save the scene.";

            return false;
        }


        if (!mEngine.ReplaceWorld(std::move(Context)) || !mGameClient.SetWorld(mEngine.GetWorldHandle()) || !mEngine.GetWorld()->BeginPlay()) {
            Error = "Cannot start the game world";

            return false;
        }

		if (Engine::FWorldContext* ActiveContext{mEngine.GetWorldContext(mEngine.GetWorldHandle())}) {
			ActiveContext->GetTransitionState().mCurrentScenePath = Startup;
		}

        mStartupScreen.reset();

        MACAW_LOG(LogGame, Log, "Game world started from '{}'.", Startup);

        return true;
    }

    /**
     * @brief 오류를 기록하고 오류 대화상자를 표시합니다.
     */
    int Game::FGameApplication::ReportFailure(const Core::FString& Error) const {
        Core::ErrorHandler::Report("Game", Error, Core::ErrorHandler::EErrorLevel::Error);

        MessageBoxW(mPlatform.GetWindowHandle(), Core::FilePath::FromUtf8(Error).c_str(), L"Cannot Run Game", MB_OK | MB_ICONERROR);

        return 1;
    }

    /**
     * @brief 메시지 처리기, 뷰포트, 엔진, 렌더러와 창을 역순으로 정리합니다.
     */
    void Game::FGameApplication::Shutdown() {
        mWantsMouseCapture = false;
        mPlatform.ReleaseMouseCapture();
        SetCursorHidden(false);
        mPlatform.GetInput().SetGameInputEnabled(false);
        mStartupScreen.reset();
        mViewport.reset();
        mGameClient.SetWorld({});
        mEngine.Shutdown();
        mEngine.SetProject(nullptr);
        mRenderer.Shutdown();
        mPlatform.Shutdown();
    }

}
