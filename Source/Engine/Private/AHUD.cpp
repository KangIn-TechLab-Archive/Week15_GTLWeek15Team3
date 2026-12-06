#include "Engine/AHUD.h"
#include "Core/FilePath.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/APlayerController.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/FSceneView.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Engine/UI/UUserWidget.h"
#include "Engine/UI/UWidgetAsset.h"
#include "Engine/UI/WidgetAssets.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Engine {

	AHUD::AHUD() = default;

	AHUD::~AHUD() {
		ClearWidgets();
	}

	void AHUD::BeginPlay() {
		Engine::AActor::BeginPlay();
	}

	void AHUD::Tick(float DeltaTime) {
		Engine::AActor::Tick(DeltaTime);

		for (const auto& Widget : mWidgets) {
			if (Widget != nullptr && Widget->IsRendered()) {
				Widget->NativeTick(DeltaTime);
			}
		}
	}

	void AHUD::EndPlay() {
		ClearWidgets();
		mPlayerOwner = {};
		Engine::AActor::EndPlay();
	}

	Engine::APlayerController* AHUD::GetOwningPlayerController() const {
		Engine::APlayerController* Controller{CoreUObject::Cast<Engine::APlayerController>(mPlayerOwner.Get())};

		return Controller != nullptr && !Controller->IsPendingDestroy() ? Controller : nullptr;
	}

	void AHUD::SetOwningPlayerController(Engine::APlayerController* Controller) {
		mPlayerOwner = Controller;
	}

	bool AHUD::IsHUDVisible() const {
		return mShowHUD;
	}

	bool AHUD::SetHUDVisible(bool Visible) {
		mShowHUD = Visible;

		return true;
	}

	bool AHUD::AddWidget(std::unique_ptr<Engine::UUserWidget> Widget, Int32 ZOrder) {
		if (Widget == nullptr) {
			return false;
		}

		Engine::UUserWidget* RawWidget{Widget.get()};
		RawWidget->SetOuter(this);
		RawWidget->SetZOrder(ZOrder);
		RawWidget->SetOwningHUD(this);
		RawWidget->NativeConstruct();
		mWidgets.push_back(std::move(Widget));

		std::stable_sort(mWidgets.begin(), mWidgets.end(), [](const std::unique_ptr<Engine::UUserWidget>& Left, const std::unique_ptr<Engine::UUserWidget>& Right) {
			const Int32 LeftZ{Left != nullptr ? Left->GetZOrder() : 0};
			const Int32 RightZ{Right != nullptr ? Right->GetZOrder() : 0};

			return LeftZ < RightZ;
		});

		return true;
	}

	Engine::UUserWidget* AHUD::AddWidgetFromAsset(const Core::FString& AssetPath, Int32 ZOrder) {
		Engine::UWorld* World{GetWorld()};
		Asset::FAssetManager* Assets{World != nullptr ? World->GetAssets() : nullptr};

		if (Assets == nullptr || AssetPath.empty()) {
			return nullptr;
		}

		Core::FString Error{};
		const Engine::UWidgetAsset* Asset{Engine::LoadWidgetAsset(*Assets, Core::FilePath::FromUtf8(AssetPath), Error)};

		if (Asset == nullptr) {
			return nullptr;
		}

		std::unique_ptr<Engine::UUserWidget> Instance{Asset->CreateUserWidget(Assets)};

		if (Instance == nullptr) {
			return nullptr;
		}

		Engine::UUserWidget* RawInstance{Instance.get()};
		RawInstance->SetSourceAssetPath(AssetPath);

		return AddWidget(std::move(Instance), ZOrder) ? RawInstance : nullptr;
	}

	namespace {
		Core::FString NormalizeWidgetAssetPath(const Core::FString& AssetPath) {
			return Core::FilePath::ToGenericUtf8(Core::FilePath::ToLower(Core::FilePath::FromUtf8(AssetPath)));
		}
	}

	Engine::UUserWidget* AHUD::FindWidgetByAsset(const Core::FString& AssetPath) const {
		if (AssetPath.empty()) {
			return nullptr;
		}

		const Core::FString Key{NormalizeWidgetAssetPath(AssetPath)};

		for (const auto& Widget : mWidgets) {
			if (Widget != nullptr && !Widget->GetSourceAssetPath().empty() && NormalizeWidgetAssetPath(Widget->GetSourceAssetPath()) == Key) {
				return Widget.get();
			}
		}

		return nullptr;
	}

	Engine::UUserWidget* AHUD::ShowWidgetAsset(const Core::FString& AssetPath, Int32 ZOrder) {
		if (Engine::UUserWidget* Existing{FindWidgetByAsset(AssetPath)}) {
			Existing->SetVisibility(Engine::ESlateVisibility::Visible);

			return Existing;
		}

		Engine::UUserWidget* Created{AddWidgetFromAsset(AssetPath, ZOrder)};

		if (Created != nullptr) {
			Created->SetVisibility(Engine::ESlateVisibility::Visible);
		}

		return Created;
	}

	bool AHUD::HideWidgetAsset(const Core::FString& AssetPath) {
		Engine::UUserWidget* Existing{FindWidgetByAsset(AssetPath)};

		return Existing != nullptr && Existing->SetVisibility(Engine::ESlateVisibility::Collapsed);
	}

	bool AHUD::RemoveWidgetAsset(const Core::FString& AssetPath) {
		return RemoveWidget(FindWidgetByAsset(AssetPath));
	}

	Engine::UWidget* AHUD::FindWidget(const Core::FString& AssetPath, const Core::FString& WidgetName) const {
		if (!AssetPath.empty()) {
			const Engine::UUserWidget* Owner{FindWidgetByAsset(AssetPath)};

			return Owner != nullptr ? Owner->FindWidgetByName(WidgetName) : nullptr;
		}

		for (const auto& Widget : mWidgets) {
			if (Widget != nullptr) {
				if (Engine::UWidget* Found{Widget->FindWidgetByName(WidgetName)}) {
					return Found;
				}
			}
		}

		return nullptr;
	}

	bool AHUD::RemoveWidget(Engine::UUserWidget* Widget) {
		if (Widget == nullptr) {
			return false;
		}

		for (Core::TArray<std::unique_ptr<Engine::UUserWidget>>::iterator It{mWidgets.begin()}; It != mWidgets.end(); ++It) {
			if (It->get() == Widget) {
				(*It)->NativeDestruct();
				(*It)->SetOwningHUD(nullptr);
				mWidgets.erase(It);

				return true;
			}
		}

		return false;
	}

	void AHUD::ClearWidgets() {
		for (const auto& Widget : mWidgets) {
			if (Widget != nullptr) {
				Widget->NativeDestruct();
				Widget->SetOwningHUD(nullptr);
			}
		}

		mWidgets.clear();
	}

	const Core::TArray<std::unique_ptr<Engine::UUserWidget>>& AHUD::GetWidgets() const {
		return mWidgets;
	}

	float AHUD::GetDesignHeight() const {
		return mDesignHeight;
	}

	bool AHUD::SetDesignHeight(float Height) {
		if (!std::isfinite(Height) || Height < 0.0f) {
			return false;
		}

		mDesignHeight = Height;

		return true;
	}

	namespace {
		// 기준 해상도 배율 (기준 높이가 없으면 1)
		float ComputeHUDScale(float DesignHeight, const FVector2& ViewportSize) {
			return DesignHeight > 1.0f ? ViewportSize.y / DesignHeight : 1.0f;
		}
	}

	void AHUD::SetLockOnMarker(bool Visible, const FVector& WorldLocation) {
		mLockOnMarker = Visible && WorldLocation.IsFinite();
		mLockOnLocation = WorldLocation;
	}

	void AHUD::SetCinematicOverlay(float AspectRatio, float FadeOpacity) {
		mCinematicAspectRatio = std::isfinite(AspectRatio) ? std::max(AspectRatio, 0.0f) : 0.0f;
		mCinematicFadeOpacity = std::isfinite(FadeOpacity) ? std::clamp(FadeOpacity, 0.0f, 1.0f) : 0.0f;
	}

	void AHUD::SetCinematicSubtitle(const Core::FString& Text, float Opacity) {
		mCinematicSubtitle = Text;
		mCinematicSubtitleOpacity = std::isfinite(Opacity) ? std::clamp(Opacity, 0.0f, 1.0f) : 0.0f;
	}

	bool AHUD::ProjectWorldToHUD(const FVector& WorldLocation, FVector2& OutPosition) const {
		const UWorld* World{GetWorld()};
		const FVector2 Size{mLastViewportSize};
		if (World == nullptr || Size.x <= 0.0f || Size.y <= 0.0f || !WorldLocation.IsFinite()) {
			return false;
		}
		// 게임 뷰포트와 같은 순서로 카메라 매니저 캐시, 없으면 활성 카메라 사용
		Engine::FSceneView View{};
		const Engine::APlayerCameraManager* Manager{World->GetPlayerCameraManager()};
		const Engine::UCameraComponent* Camera{World->GetActiveCamera()};
		const bool HasView{Manager != nullptr && Manager->HasCameraCache() ? Manager->GetCameraCacheView().CalcSceneView(Size, View)
			: Camera != nullptr && Camera->GetCameraView(Size, View)};
		if (!HasView) {
			return false;
		}
		// 카메라 앞쪽 거리로 뒤에 있는 점을 걸러냄
		if ((WorldLocation - View.mLocation).Dot(View.mForward) <= 0.05f) {
			return false;
		}
		const FVector Ndc{View.mViewProjection.TransformPosition(WorldLocation)};
		const float Scale{ComputeHUDScale(mDesignHeight, Size)};
		OutPosition = FVector2{(Ndc.x * 0.5f + 0.5f) * Size.x / Scale, (0.5f - Ndc.y * 0.5f) * Size.y / Scale};
		return std::isfinite(OutPosition.x) && std::isfinite(OutPosition.y);
	}

	void AHUD::CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const {
		mLastViewportSize = ViewportSize;
		if (!mShowHUD || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return;
		}

		if (mCinematicAspectRatio > 0.0f || mCinematicFadeOpacity > 0.0f) {
			const float Width{ViewportSize.x};
			const float Height{ViewportSize.y};
			const float BarHeight{mCinematicAspectRatio > 0.0f ? std::max(0.0f, (Height - Width / mCinematicAspectRatio) * 0.5f) : 0.0f};
			const float BarWidth{mCinematicAspectRatio > 0.0f ? std::max(0.0f, (Width - Height * mCinematicAspectRatio) * 0.5f) : 0.0f};
			const FVector4 Black{0.0f, 0.0f, 0.0f, 1.0f};
			OutDrawList.AddSolidRect({0.0f, 0.0f, Width, BarHeight}, Black, 0);
			OutDrawList.AddSolidRect({0.0f, Height - BarHeight, Width, BarHeight}, Black, 0);
			OutDrawList.AddSolidRect({0.0f, 0.0f, BarWidth, Height}, Black, 0);
			OutDrawList.AddSolidRect({Width - BarWidth, 0.0f, BarWidth, Height}, Black, 0);
			OutDrawList.AddSolidRect({0.0f, 0.0f, Width, Height}, {0.0f, 0.0f, 0.0f, mCinematicFadeOpacity}, 2);
			if (!mCinematicSubtitle.empty() && mCinematicSubtitleOpacity > 0.0f) {
				// 아래 레터박스 안 가운데에 그리고, 바가 너무 얇으면 화면 아래 12%를 사용. 암전 위에도 보이도록 페이드보다 위에 그림
				const float Band{std::max(BarHeight, Height * 0.12f)};
				OutDrawList.AddText({0.0f, Height - Band, Width, Band}, mCinematicSubtitle, Height * 0.031f,
					{0.92f, 0.89f, 0.82f, mCinematicSubtitleOpacity}, Engine::EWidgetHorizontalAlignment::Center, Engine::EWidgetVerticalAlignment::Center, 3);
			}
			return;
		}

		const float Scale{ComputeHUDScale(mDesignHeight, ViewportSize)};

		// 락온 점: 3D 장면·후처리 뒤 화면 픽셀 공간에서 다른 위젯보다 위에 1px 가로줄로 채운 작은 흰 원을 그림
		FVector2 LockOn{};
		if (mLockOnMarker && ProjectWorldToHUD(mLockOnLocation, LockOn)) {
			constexpr Int32 LockOnZOrder{1 << 20};
			const float Radius{std::max(1.5f, ViewportSize.y * 0.003f)};
			const FVector2 Center{LockOn.x * Scale, LockOn.y * Scale};
			for (float Y = -Radius; Y < Radius; Y += 1.0f) {
				const float Mid{Y + 0.5f};
				const float HalfWidth{std::sqrt(std::max(0.0f, Radius * Radius - Mid * Mid))};
				OutDrawList.AddSolidRect({Center.x - HalfWidth, Center.y + Y, HalfWidth * 2.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 0.95f}, LockOnZOrder);
			}
		}

		if (std::fabs(Scale - 1.0f) <= 0.0001f) {
			const Engine::FWidgetRect FullViewport{0.0f, 0.0f, ViewportSize.x, ViewportSize.y};

			for (const auto& Widget : mWidgets) {
				if (Widget != nullptr && Widget->IsRendered()) {
					Widget->CollectDrawCommands(FullViewport, 1.0f, 0, OutDrawList);
				}
			}

			return;
		}

		// 기준 해상도 공간에서 배치한 뒤 화면 픽셀로 확대/축소해 옮김
		const Engine::FWidgetRect DesignViewport{0.0f, 0.0f, ViewportSize.x / Scale, ViewportSize.y / Scale};
		Engine::FWidgetDrawList DesignList{};

		for (const auto& Widget : mWidgets) {
			if (Widget != nullptr && Widget->IsRendered()) {
				Widget->CollectDrawCommands(DesignViewport, 1.0f, 0, DesignList);
			}
		}

		for (const Engine::FWidgetDrawCommand& Command : DesignList.GetCommands()) {
			const Engine::FWidgetRect Rect{Command.mRect.mX * Scale, Command.mRect.mY * Scale, Command.mRect.mWidth * Scale, Command.mRect.mHeight * Scale};

			if (Command.mType == Engine::EWidgetDrawCommandType::Text) {
				OutDrawList.AddText(Rect, Command.mText, Command.mFontSize * Scale, Command.mColor, Command.mHorizontalAlignment, Command.mVerticalAlignment, Command.mZOrder, Command.mFontName);
			} else if (Command.mEffect.x > 0.0f) {
				// 셰이더 효과(액체 채움 등)는 효과 값까지 그대로 옮김
				OutDrawList.AddEffectRect(Rect, Command.mTexture, Command.mColor, Command.mEffect, Command.mZOrder);
			} else if (Command.mType == Engine::EWidgetDrawCommandType::TexturedRect) {
				OutDrawList.AddTexturedRect(Rect, Command.mTexture, Command.mUVRect, Command.mColor, Command.mZOrder);
			} else {
				OutDrawList.AddSolidRect(Rect, Command.mColor, Command.mZOrder);
			}
		}
	}

	bool AHUD::HandlePointerMove(const FVector2& PointerPosition, const FVector2& ViewportSize) {
		if (!mShowHUD || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return false;
		}

		const float Scale{ComputeHUDScale(mDesignHeight, ViewportSize)};
		const Engine::FWidgetRect FullViewport{0.0f, 0.0f, ViewportSize.x / Scale, ViewportSize.y / Scale};
		const FVector2 Pointer{PointerPosition.x / Scale, PointerPosition.y / Scale};
		bool Handled{};

		for (Index_t Index{mWidgets.size()}; Index > 0; --Index) {
			Engine::UUserWidget* Widget{mWidgets[Index - 1].get()};

			if (Widget != nullptr && Widget->IsRendered() && Widget->HandlePointerMove(FullViewport, Pointer)) {
				Handled = true;
			}
		}

		return Handled;
	}

	bool AHUD::HandlePointerDown(const FVector2& PointerPosition, const FVector2& ViewportSize) {
		if (!mShowHUD || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return false;
		}

		const float Scale{ComputeHUDScale(mDesignHeight, ViewportSize)};
		const Engine::FWidgetRect FullViewport{0.0f, 0.0f, ViewportSize.x / Scale, ViewportSize.y / Scale};
		const FVector2 Pointer{PointerPosition.x / Scale, PointerPosition.y / Scale};

		for (Index_t Index{mWidgets.size()}; Index > 0; --Index) {
			Engine::UUserWidget* Widget{mWidgets[Index - 1].get()};

			if (Widget != nullptr && Widget->IsHitTestable() && Widget->HandlePointerDown(FullViewport, Pointer)) {
				return true;
			}
		}

		return false;
	}

	bool AHUD::HandlePointerUp(const FVector2& PointerPosition, const FVector2& ViewportSize) {
		if (!mShowHUD || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return false;
		}

		const float Scale{ComputeHUDScale(mDesignHeight, ViewportSize)};
		const Engine::FWidgetRect FullViewport{0.0f, 0.0f, ViewportSize.x / Scale, ViewportSize.y / Scale};
		const FVector2 Pointer{PointerPosition.x / Scale, PointerPosition.y / Scale};
		bool Handled{};

		for (Index_t Index{mWidgets.size()}; Index > 0; --Index) {
			Engine::UUserWidget* Widget{mWidgets[Index - 1].get()};

			if (Widget != nullptr && Widget->IsRendered() && Widget->HandlePointerUp(FullViewport, Pointer)) {
				Handled = true;
			}
		}

		return Handled;
	}

}
