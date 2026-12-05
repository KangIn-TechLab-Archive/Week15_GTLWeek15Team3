#pragma once

#include "Core/Math/FVector2.h"
#include "Core/Math/FVector4.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/TDelegate.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/UI/UWidget.h"
#include "UListBox.generated.h"

namespace Asset {
	class UTexture2D;
}

namespace Engine {

	// 세로 목록 + 선택 모델 위젯 (타이틀 메뉴, 시스템 메뉴 등)
	// 항목은 문자열 배열, 한 줄 높이(ItemHeight)로 위에서 아래로 쌓습니다.
	// 선택 항목 뒤에 하이라이트 텍스처를 그리고, 보이는 줄 수(VisibleItemCount)보다 항목이 많으면 선택을 따라 스크롤하며 위/아래 표시를 그립니다.
	UCLASS()
	class UListBox : public Engine::UWidget {
		GENERATED_BODY()

	public:
		// 선택 항목이 바뀌었을 때 (새 인덱스, 0부터)
		using FOnSelectionChangedDelegate = CoreUObject::TDelegate<Int32>;
		// 선택 항목을 확정했을 때 (확정한 인덱스, 0부터)
		using FOnConfirmedDelegate = CoreUObject::TDelegate<Int32>;

	public:
		UListBox();
		~UListBox() override;

	public:
		// ── 항목 ──
		const Core::TArray<Core::FString>& GetItems() const;
		// 항목을 통째로 바꿉니다. 선택 인덱스는 범위 안으로 맞춥니다.
		void SetItems(const Core::TArray<Core::FString>& Items);
		// "A|B|C" 형식 문자열로 항목 지정 (위젯 에셋 노드용)
		void SetItemsFromString(const Core::FString& Joined);
		Int32 GetItemCount() const;
		const Core::FString* GetItem(Int32 Index) const;
		bool SetItem(Int32 Index, const Core::FString& Text);

		// ── 선택 모델 ──
		// 항목이 없으면 -1
		Int32 GetSelectedIndex() const;
		// 범위 밖이면 false. 바뀌면 OnSelectionChanged 호출
		bool SetSelectedIndex(Int32 Index);
		// 다음/이전 항목으로 이동. 끝에서 Wrap이 켜져 있으면 반대쪽 끝으로 돌아감. 움직였으면 true
		bool SelectNext();
		bool SelectPrevious();
		// 현재 선택을 확정하고 OnConfirmed 호출. 항목이 없으면 false
		bool Confirm();

		bool GetWrapSelection() const;
		void SetWrapSelection(bool Wrap);

		FOnSelectionChangedDelegate& GetOnSelectionChanged();
		FOnConfirmedDelegate& GetOnConfirmed();

		// ── 배치 ──
		float GetItemHeight() const;
		bool SetItemHeight(float Height);
		// 한 번에 보이는 줄 수 (0이면 전부)
		Int32 GetVisibleItemCount() const;
		void SetVisibleItemCount(Int32 Count);
		// 맨 위에 보이는 항목 인덱스
		Int32 GetScrollOffset() const;

		// ── 모양 ──
		float GetFontSize() const;
		bool SetFontSize(float FontSize);
		const Core::FString& GetFontName() const;
		void SetFontName(const Core::FString& FontName);
		Engine::EWidgetHorizontalAlignment GetHorizontalAlignment() const;
		void SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment Alignment);

		// 일반 항목 / 선택 항목 / 위아래에 더 있을 때 가장자리 항목 글자 색
		bool SetItemColor(const FVector4& Color);
		bool SetSelectedColor(const FVector4& Color);
		bool SetEdgeColor(const FVector4& Color);
		const FVector4& GetItemColor() const;
		const FVector4& GetSelectedColor() const;
		const FVector4& GetEdgeColor() const;

		// 선택 하이라이트 (텍스처가 없으면 단색). 크기 0이면 줄 크기, 줄 중심에 맞춰 그림
		void SetHighlightTexture(Asset::UTexture2D* Texture);
		Asset::UTexture2D* GetHighlightTexture() const;
		bool SetHighlightColor(const FVector4& Color);
		const FVector4& GetHighlightColor() const;
		void SetHighlightSize(const FVector2& Size);
		const FVector2& GetHighlightSize() const;

		// 스크롤 표시 (아래쪽 화살표 텍스처, 위쪽은 상하 반전해서 그림). 텍스처가 없으면 그리지 않음
		void SetIndicatorTexture(Asset::UTexture2D* Texture);
		Asset::UTexture2D* GetIndicatorTexture() const;
		bool SetIndicatorColor(const FVector4& Color);
		void SetIndicatorSize(const FVector2& Size);

		// 위젯 영역 안에서 줄 하나의 사각형 (Slot은 보이는 줄 번호, 0이 맨 위)
		Engine::FWidgetRect ComputeRowRect(const Engine::FWidgetRect& AllocatedRect, Int32 Slot) const;

		void NativeTick(float DeltaTime) override;
		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;
		// 마우스를 올리면 그 줄을 선택, 누른 줄에서 떼면 확정
		bool HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;
		bool HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;
		bool HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;

	private:
		Int32 GetRowCount() const;
		Int32 HitTestItem(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) const;
		void ClampSelection();
		void ScrollToSelection();

	private:
		UPROPERTY(Edit, Serialize, Category = "Selection", Getter = GetSelectedIndex, Setter = SetSelectedIndex)
		Int32 mSelectedIndex{};

		UPROPERTY(Edit, Serialize, Category = "Selection", Getter = GetWrapSelection, Setter = SetWrapSelection)
		bool mWrapSelection{true};

		UPROPERTY(Edit, Serialize, Category = "Layout", Getter = GetItemHeight, Setter = SetItemHeight)
		float mItemHeight{40.0f};

		UPROPERTY(Edit, Serialize, Category = "Layout", Getter = GetVisibleItemCount, Setter = SetVisibleItemCount)
		Int32 mVisibleItemCount{};

		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetFontSize, Setter = SetFontSize)
		float mFontSize{24.0f};

		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetFontName, Setter = SetFontName)
		Core::FString mFontName{};

		Core::TArray<Core::FString> mItems{};
		Int32 mScrollOffset{};
		Int32 mPressedIndex{-1};
		// 선택이 바뀐 뒤 하이라이트가 서서히 나타나도록 경과 시간 기록
		float mHighlightAge{1.0f};

		FVector4 mItemColor{0.82f, 0.80f, 0.74f, 1.0f};
		FVector4 mSelectedColor{0.94f, 0.91f, 0.83f, 1.0f};
		FVector4 mEdgeColor{0.50f, 0.48f, 0.42f, 1.0f};
		FVector4 mHighlightColor{1.0f, 1.0f, 1.0f, 1.0f};
		FVector4 mIndicatorColor{1.0f, 1.0f, 1.0f, 1.0f};
		FVector2 mHighlightSize{0.0f, 0.0f};
		FVector2 mIndicatorSize{26.0f, 18.0f};
		Engine::EWidgetHorizontalAlignment mHorizontalAlignment{Engine::EWidgetHorizontalAlignment::Center};
		CoreUObject::TObjectRef<Asset::UTexture2D> mHighlightTexture{};
		CoreUObject::TObjectRef<Asset::UTexture2D> mIndicatorTexture{};

		FOnSelectionChangedDelegate mOnSelectionChanged{};
		FOnConfirmedDelegate mOnConfirmed{};
	};

}
