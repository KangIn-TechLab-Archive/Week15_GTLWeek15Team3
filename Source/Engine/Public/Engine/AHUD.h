#pragma once

#include "Core/Math/FVector2.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"

#include <memory>

#include "AHUD.generated.h"

namespace Engine {

	class APlayerController;
	class UUserWidget;
	class UWidget;
	struct FWidgetDrawList;

	// 월드 단위 인게임 HUD 위젯을 소유하고 그리기 커맨드를 수집하는 액터
	UCLASS()
	class AHUD : public Engine::AActor {
		GENERATED_BODY()

	public:
		AHUD();
		~AHUD() override;

	public:
		void BeginPlay() override;
		void Tick(float DeltaTime) override;
		void EndPlay() override;

		Engine::APlayerController* GetOwningPlayerController() const;
		void SetOwningPlayerController(Engine::APlayerController* Controller);

		bool IsHUDVisible() const;
		bool SetHUDVisible(bool Visible);

		void SetCinematicOverlay(float AspectRatio, float FadeOpacity);
		// 보스전 락온 표시. 월드 위치에 깊이 없이 HUD 맨 위 흰 링을 그림
		void SetLockOnMarker(bool Visible, const FVector& WorldLocation);
		bool HasLockOnMarker() const { return mLockOnMarker; }
		// 시네마틱 오버레이가 켜져 있을 때 아래 레터박스 안에 그리는 자막 한 줄 (빈 문자열이면 숨김)
		void SetCinematicSubtitle(const Core::FString& Text, float Opacity);

		// 기준 해상도 높이 (0이면 픽셀 그대로). 예: 900이면 900px 기준으로 배치한 위젯을 화면 높이에 맞춰 확대/축소
		float GetDesignHeight() const;
		bool SetDesignHeight(float Height);

		// 위젯 소유권을 등록하고 뷰포트 표시 계층에 추가
		bool AddWidget(std::unique_ptr<Engine::UUserWidget> Widget, Int32 ZOrder = 0);
		Engine::UUserWidget* AddWidgetFromAsset(const Core::FString& AssetPath, Int32 ZOrder = 0);
		bool RemoveWidget(Engine::UUserWidget* Widget);
		void ClearWidgets();

		const Core::TArray<std::unique_ptr<Engine::UUserWidget>>& GetWidgets() const;

		// 에셋 경로로 만든 위젯 인스턴스를 찾음 (경로는 대소문자와 구분자를 무시하고 비교)
		Engine::UUserWidget* FindWidgetByAsset(const Core::FString& AssetPath) const;

		// 에셋 위젯이 이미 있으면 다시 표시하고, 없으면 로드해 추가
		Engine::UUserWidget* ShowWidgetAsset(const Core::FString& AssetPath, Int32 ZOrder = 0);

		// 에셋 위젯을 파괴하지 않고 숨김 (상태 유지)
		bool HideWidgetAsset(const Core::FString& AssetPath);
		bool RemoveWidgetAsset(const Core::FString& AssetPath);

		// 에셋 위젯 안에서 노드 이름으로 위젯 검색 (AssetPath가 비어 있으면 모든 HUD 위젯 검색)
		Engine::UWidget* FindWidget(const Core::FString& AssetPath, const Core::FString& WidgetName) const;

		// 현재 HUD에 등록된 가시 위젯을 드로우 리스트에 수집
		virtual void CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const;

		// 월드 위치를 기준 해상도 HUD 좌표(왼쪽 위 원점)로 변환. 카메라 뒤이거나 뷰포트를 아직 모르면 false
		bool ProjectWorldToHUD(const FVector& WorldLocation, FVector2& OutPosition) const;

		// 포인터 이동 및 클릭 입력을 활성 위젯에 전달
		virtual bool HandlePointerMove(const FVector2& PointerPosition, const FVector2& ViewportSize);
		virtual bool HandlePointerDown(const FVector2& PointerPosition, const FVector2& ViewportSize);
		virtual bool HandlePointerUp(const FVector2& PointerPosition, const FVector2& ViewportSize);

	private:
		UPROPERTY(Edit, Serialize, Category = "HUD", Getter = IsHUDVisible, Setter = SetHUDVisible)
		bool mShowHUD{true};

		UPROPERTY(Edit, Serialize, Category = "HUD", Getter = GetDesignHeight, Setter = SetDesignHeight)
		float mDesignHeight{};

		float mCinematicAspectRatio{};
		float mCinematicFadeOpacity{};
		bool mLockOnMarker{};
		FVector mLockOnLocation{};
		Core::FString mCinematicSubtitle{};
		float mCinematicSubtitleOpacity{};
		mutable FVector2 mLastViewportSize{};

		CoreUObject::TObjectRef<Engine::APlayerController> mPlayerOwner{};
		Core::TArray<std::unique_ptr<Engine::UUserWidget>> mWidgets{};
	};

}
