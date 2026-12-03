#include "Engine/UI/UUserWidget.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AHUD.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UPanelWidget.h"
#include "Engine/UWorld.h"

#include <utility>

namespace Engine {

	UUserWidget::UUserWidget() = default;

	UUserWidget::~UUserWidget() {
		if (mConstructed) {
			NativeDestruct();
		}

		if (mRootWidget != nullptr) {
			mRootWidget->SetParentWidget(nullptr);
		}
	}

	void UUserWidget::NativeConstruct() {
		mConstructed = true;
	}

	void UUserWidget::NativeDestruct() {
		mConstructed = false;
		mInViewport = false;
	}

	Engine::UWidget* UUserWidget::SetRootWidget(std::unique_ptr<Engine::UWidget> RootWidget) {
		if (mRootWidget != nullptr) {
			mRootWidget->SetParentWidget(nullptr);
		}

		mRootWidget = std::move(RootWidget);

		if (mRootWidget != nullptr) {
			mRootWidget->SetParentWidget(this);
			mRootWidget->SetOuter(this);
		}

		return mRootWidget.get();
	}

	Engine::UWidget* UUserWidget::GetRootWidget() const {
		return mRootWidget.get();
	}

	namespace {
		Engine::UWidget* FindWidgetRecursive(Engine::UWidget* Widget, const Core::FString& Name) {
			if (Widget == nullptr) {
				return nullptr;
			}

			if (Widget->GetName() == Name) {
				return Widget;
			}

			if (const Engine::UPanelWidget* Panel{CoreUObject::Cast<Engine::UPanelWidget>(Widget)}) {
				for (const auto& Child : Panel->GetChildren()) {
					if (Engine::UWidget* Found{FindWidgetRecursive(Child.get(), Name)}) {
						return Found;
					}
				}
			} else if (const Engine::UButton* Button{CoreUObject::Cast<Engine::UButton>(Widget)}) {
				return FindWidgetRecursive(Button->GetContent(), Name);
			} else if (const Engine::UUserWidget* Nested{CoreUObject::Cast<Engine::UUserWidget>(Widget)}) {
				return FindWidgetRecursive(Nested->GetRootWidget(), Name);
			}

			return nullptr;
		}
	}

	Engine::UWidget* UUserWidget::FindWidgetByName(const Core::FString& Name) const {
		return Name.empty() ? nullptr : FindWidgetRecursive(mRootWidget.get(), Name);
	}

	const Core::FString& UUserWidget::GetSourceAssetPath() const {
		return mSourceAssetPath;
	}

	void UUserWidget::SetSourceAssetPath(const Core::FString& AssetPath) {
		mSourceAssetPath = AssetPath;
	}

	bool UUserWidget::AddWidgetToWorldHUD(Engine::UWorld* World, std::unique_ptr<Engine::UUserWidget> Widget, Int32 ZOrder) {
		if (World == nullptr || Widget == nullptr) {
			return false;
		}

		Engine::AHUD* Hud{World->GetHUD()};

		return Hud != nullptr && Hud->AddWidget(std::move(Widget), ZOrder);
	}

	bool UUserWidget::RemoveFromParent() {
		Engine::AHUD* Hud{GetOwningHUD()};

		if (Hud == nullptr) {
			return false;
		}

		return Hud->RemoveWidget(this);
	}

	bool UUserWidget::IsConstructed() const {
		return mConstructed;
	}

	bool UUserWidget::IsInViewport() const {
		return mInViewport;
	}

	void UUserWidget::SetOwningHUD(Engine::AHUD* Hud) {
		mOwningHUD = Hud;
		mInViewport = Hud != nullptr;
	}

	Engine::AHUD* UUserWidget::GetOwningHUD() const {
		return CoreUObject::Cast<Engine::AHUD>(mOwningHUD.Get());
	}

	void UUserWidget::NativeTick(float DeltaTime) {
		Engine::UWidget::NativeTick(DeltaTime);

		if (mRootWidget != nullptr) {
			mRootWidget->NativeTick(DeltaTime);
		}
	}

	void UUserWidget::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered() || mRootWidget == nullptr) {
			return;
		}

		const float NextOpacity{EffectiveOpacity * GetRenderOpacity()};

		if (NextOpacity <= 0.0001f) {
			return;
		}

		mRootWidget->CollectDrawCommands(AllocatedRect, NextOpacity, BaseZOrder + GetZOrder(), OutDrawList);
	}

	bool UUserWidget::HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		return IsRendered() && mRootWidget != nullptr && mRootWidget->HandlePointerMove(AllocatedRect, PointerPosition);
	}

	bool UUserWidget::HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		return IsHitTestable() && mRootWidget != nullptr && mRootWidget->HandlePointerDown(AllocatedRect, PointerPosition);
	}

	bool UUserWidget::HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		return IsRendered() && mRootWidget != nullptr && mRootWidget->HandlePointerUp(AllocatedRect, PointerPosition);
	}

}
