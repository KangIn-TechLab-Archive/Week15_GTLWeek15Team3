#include "Engine/UI/UListBox.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	namespace {
		// 선택이 바뀐 뒤 하이라이트가 완전히 나타나기까지 걸리는 시간 (초)
		constexpr float HighlightFadeSeconds{0.12f};

		bool Contains(const Engine::FWidgetRect& Rect, const FVector2& Point) {
			return Point.x >= Rect.mX && Point.x < Rect.mX + Rect.mWidth && Point.y >= Rect.mY && Point.y < Rect.mY + Rect.mHeight;
		}

		FVector4 WithAlpha(const FVector4& Color, float Opacity) {
			return {Color.x, Color.y, Color.z, Color.w * Opacity};
		}
	}

	UListBox::UListBox() = default;

	UListBox::~UListBox() = default;

	const Core::TArray<Core::FString>& UListBox::GetItems() const {
		return mItems;
	}

	void UListBox::SetItems(const Core::TArray<Core::FString>& Items) {
		const Int32 Previous{GetSelectedIndex()};
		mItems = Items;
		ClampSelection();
		ScrollToSelection();

		if (GetSelectedIndex() != Previous) {
			mHighlightAge = 0.0f;
			mOnSelectionChanged.Broadcast(GetSelectedIndex());
		}
	}

	void UListBox::SetItemsFromString(const Core::FString& Joined) {
		Core::TArray<Core::FString> Items{};
		std::size_t Start{};

		while (Start <= Joined.size()) {
			const std::size_t Bar{Joined.find('|', Start)};
			const std::size_t End{Bar == Core::FString::npos ? Joined.size() : Bar};
			Items.push_back(Joined.substr(Start, End - Start));

			if (Bar == Core::FString::npos) {
				break;
			}

			Start = Bar + 1u;
		}

		// 빈 문자열은 항목 없음
		if (Items.size() == 1u && Items.front().empty()) {
			Items.clear();
		}

		SetItems(Items);
	}

	Int32 UListBox::GetItemCount() const {
		return static_cast<Int32>(mItems.size());
	}

	const Core::FString* UListBox::GetItem(Int32 Index) const {
		return Index >= 0 && Index < GetItemCount() ? &mItems[static_cast<std::size_t>(Index)] : nullptr;
	}

	bool UListBox::SetItem(Int32 Index, const Core::FString& Text) {
		if (Index < 0 || Index >= GetItemCount()) {
			return false;
		}

		mItems[static_cast<std::size_t>(Index)] = Text;

		return true;
	}

	Int32 UListBox::GetSelectedIndex() const {
		return mItems.empty() ? -1 : mSelectedIndex;
	}

	bool UListBox::SetSelectedIndex(Int32 Index) {
		if (mItems.empty()) {
			// 항목을 넣기 전(에셋 로드 중 등)에 지정한 값은 기억만 해 둠
			mSelectedIndex = std::max(Index, 0);

			return false;
		}

		if (Index < 0 || Index >= GetItemCount()) {
			return false;
		}

		if (Index == mSelectedIndex) {
			return true;
		}

		mSelectedIndex = Index;
		mHighlightAge = 0.0f;
		ScrollToSelection();
		mOnSelectionChanged.Broadcast(mSelectedIndex);

		return true;
	}

	bool UListBox::SelectNext() {
		const Int32 Count{GetItemCount()};

		if (Count <= 1) {
			return false;
		}

		if (mSelectedIndex + 1 < Count) {
			return SetSelectedIndex(mSelectedIndex + 1);
		}

		return mWrapSelection && SetSelectedIndex(0);
	}

	bool UListBox::SelectPrevious() {
		const Int32 Count{GetItemCount()};

		if (Count <= 1) {
			return false;
		}

		if (mSelectedIndex > 0) {
			return SetSelectedIndex(mSelectedIndex - 1);
		}

		return mWrapSelection && SetSelectedIndex(Count - 1);
	}

	bool UListBox::Confirm() {
		if (mItems.empty()) {
			return false;
		}

		mOnConfirmed.Broadcast(mSelectedIndex);

		return true;
	}

	bool UListBox::GetWrapSelection() const {
		return mWrapSelection;
	}

	void UListBox::SetWrapSelection(bool Wrap) {
		mWrapSelection = Wrap;
	}

	UListBox::FOnSelectionChangedDelegate& UListBox::GetOnSelectionChanged() {
		return mOnSelectionChanged;
	}

	UListBox::FOnConfirmedDelegate& UListBox::GetOnConfirmed() {
		return mOnConfirmed;
	}

	float UListBox::GetItemHeight() const {
		return mItemHeight;
	}

	bool UListBox::SetItemHeight(float Height) {
		if (!std::isfinite(Height) || Height <= 0.0f) {
			return false;
		}

		mItemHeight = Height;

		return true;
	}

	Int32 UListBox::GetVisibleItemCount() const {
		return mVisibleItemCount;
	}

	void UListBox::SetVisibleItemCount(Int32 Count) {
		mVisibleItemCount = std::max(Count, 0);
		ScrollToSelection();
	}

	Int32 UListBox::GetScrollOffset() const {
		return mScrollOffset;
	}

	float UListBox::GetFontSize() const {
		return mFontSize;
	}

	bool UListBox::SetFontSize(float FontSize) {
		if (!std::isfinite(FontSize) || FontSize <= 0.0f) {
			return false;
		}

		mFontSize = FontSize;

		return true;
	}

	const Core::FString& UListBox::GetFontName() const {
		return mFontName;
	}

	void UListBox::SetFontName(const Core::FString& FontName) {
		mFontName = FontName;
	}

	Engine::EWidgetHorizontalAlignment UListBox::GetHorizontalAlignment() const {
		return mHorizontalAlignment;
	}

	void UListBox::SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment Alignment) {
		mHorizontalAlignment = Alignment;
	}

	bool UListBox::SetItemColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mItemColor = Color;

		return true;
	}

	bool UListBox::SetSelectedColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mSelectedColor = Color;

		return true;
	}

	bool UListBox::SetEdgeColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mEdgeColor = Color;

		return true;
	}

	const FVector4& UListBox::GetItemColor() const {
		return mItemColor;
	}

	const FVector4& UListBox::GetSelectedColor() const {
		return mSelectedColor;
	}

	const FVector4& UListBox::GetEdgeColor() const {
		return mEdgeColor;
	}

	void UListBox::SetHighlightTexture(Asset::UTexture2D* Texture) {
		mHighlightTexture = Texture;
	}

	Asset::UTexture2D* UListBox::GetHighlightTexture() const {
		return CoreUObject::Cast<Asset::UTexture2D>(mHighlightTexture.Get());
	}

	bool UListBox::SetHighlightColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mHighlightColor = Color;

		return true;
	}

	const FVector4& UListBox::GetHighlightColor() const {
		return mHighlightColor;
	}

	void UListBox::SetHighlightSize(const FVector2& Size) {
		mHighlightSize = {std::max(Size.x, 0.0f), std::max(Size.y, 0.0f)};
	}

	const FVector2& UListBox::GetHighlightSize() const {
		return mHighlightSize;
	}

	void UListBox::SetIndicatorTexture(Asset::UTexture2D* Texture) {
		mIndicatorTexture = Texture;
	}

	Asset::UTexture2D* UListBox::GetIndicatorTexture() const {
		return CoreUObject::Cast<Asset::UTexture2D>(mIndicatorTexture.Get());
	}

	bool UListBox::SetIndicatorColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mIndicatorColor = Color;

		return true;
	}

	void UListBox::SetIndicatorSize(const FVector2& Size) {
		mIndicatorSize = {std::max(Size.x, 0.0f), std::max(Size.y, 0.0f)};
	}

	Engine::FWidgetRect UListBox::ComputeRowRect(const Engine::FWidgetRect& AllocatedRect, Int32 Slot) const {
		return {AllocatedRect.mX, AllocatedRect.mY + static_cast<float>(Slot) * mItemHeight, AllocatedRect.mWidth, mItemHeight};
	}

	Int32 UListBox::GetRowCount() const {
		const Int32 Count{GetItemCount()};

		return mVisibleItemCount > 0 ? std::min(mVisibleItemCount, Count) : Count;
	}

	Int32 UListBox::HitTestItem(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) const {
		const Int32 Rows{GetRowCount()};

		for (Int32 Slot = 0; Slot < Rows; ++Slot) {
			if (Contains(ComputeRowRect(AllocatedRect, Slot), PointerPosition)) {
				return mScrollOffset + Slot;
			}
		}

		return -1;
	}

	void UListBox::ClampSelection() {
		mSelectedIndex = mItems.empty() ? 0 : std::clamp(mSelectedIndex, 0, GetItemCount() - 1);
	}

	void UListBox::ScrollToSelection() {
		const Int32 Rows{GetRowCount()};
		const Int32 MaxOffset{std::max(GetItemCount() - Rows, 0)};

		if (mSelectedIndex < mScrollOffset) {
			mScrollOffset = mSelectedIndex;
		} else if (Rows > 0 && mSelectedIndex >= mScrollOffset + Rows) {
			mScrollOffset = mSelectedIndex - Rows + 1;
		}

		mScrollOffset = std::clamp(mScrollOffset, 0, MaxOffset);
	}

	void UListBox::NativeTick(float DeltaTime) {
		Engine::UWidget::NativeTick(DeltaTime);

		if (mHighlightAge < HighlightFadeSeconds) {
			mHighlightAge = std::min(mHighlightAge + std::max(DeltaTime, 0.0f), HighlightFadeSeconds);
		}
	}

	void UListBox::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered() || mItems.empty()) {
			return;
		}

		const float Opacity{EffectiveOpacity * GetRenderOpacity()};

		if (Opacity <= 0.0001f) {
			return;
		}

		const Int32 ZOrder{BaseZOrder + GetZOrder()};
		const Int32 Rows{GetRowCount()};
		const bool MoreAbove{mScrollOffset > 0};
		const bool MoreBelow{mScrollOffset + Rows < GetItemCount()};

		// 선택 하이라이트 (글자보다 한 단계 뒤)
		const Int32 SelectedSlot{mSelectedIndex - mScrollOffset};

		if (SelectedSlot >= 0 && SelectedSlot < Rows) {
			const Engine::FWidgetRect Row{ComputeRowRect(AllocatedRect, SelectedSlot)};
			const float Width{mHighlightSize.x > 0.0f ? mHighlightSize.x : Row.mWidth};
			const float Height{mHighlightSize.y > 0.0f ? mHighlightSize.y : Row.mHeight};
			const Engine::FWidgetRect Highlight{Row.mX + (Row.mWidth - Width) * 0.5f, Row.mY + (Row.mHeight - Height) * 0.5f, Width, Height};
			const float Fade{std::clamp(mHighlightAge / HighlightFadeSeconds, 0.0f, 1.0f)};
			const FVector4 Color{WithAlpha(mHighlightColor, Opacity * Fade)};

			if (Color.w > 0.0001f) {
				if (Asset::UTexture2D* Texture{GetHighlightTexture()}) {
					OutDrawList.AddTexturedRect(Highlight, Texture, FVector4{0.0f, 0.0f, 1.0f, 1.0f}, Color, ZOrder);
				} else {
					OutDrawList.AddSolidRect(Highlight, Color, ZOrder);
				}
			}
		}

		// 항목 글자
		for (Int32 Slot = 0; Slot < Rows; ++Slot) {
			const Int32 Index{mScrollOffset + Slot};
			const bool Selected{Index == mSelectedIndex};
			const bool Edge{(MoreAbove && Slot == 0) || (MoreBelow && Slot == Rows - 1)};
			const FVector4& Base{Selected ? mSelectedColor : (Edge ? mEdgeColor : mItemColor)};
			const FVector4 Color{WithAlpha(Base, Opacity)};

			if (Color.w <= 0.0001f || mItems[static_cast<std::size_t>(Index)].empty()) {
				continue;
			}

			OutDrawList.AddText(ComputeRowRect(AllocatedRect, Slot), mItems[static_cast<std::size_t>(Index)], mFontSize, Color, mHorizontalAlignment, Engine::EWidgetVerticalAlignment::Center, ZOrder + 1, mFontName);
		}

		// 스크롤 표시: 목록 바로 아래(더 있음) / 바로 위(위에 더 있음, 상하 반전)
		Asset::UTexture2D* Indicator{GetIndicatorTexture()};

		if (Indicator != nullptr && mIndicatorSize.x > 0.0f && mIndicatorSize.y > 0.0f) {
			const FVector4 Color{WithAlpha(mIndicatorColor, Opacity)};
			const float X{AllocatedRect.mX + (AllocatedRect.mWidth - mIndicatorSize.x) * 0.5f};

			if (MoreBelow) {
				const Engine::FWidgetRect Below{X, AllocatedRect.mY + static_cast<float>(Rows) * mItemHeight, mIndicatorSize.x, mIndicatorSize.y};
				OutDrawList.AddTexturedRect(Below, Indicator, FVector4{0.0f, 0.0f, 1.0f, 1.0f}, Color, ZOrder + 1);
			}

			if (MoreAbove) {
				const Engine::FWidgetRect Above{X, AllocatedRect.mY - mIndicatorSize.y, mIndicatorSize.x, mIndicatorSize.y};
				OutDrawList.AddTexturedRect(Above, Indicator, FVector4{0.0f, 1.0f, 1.0f, 0.0f}, Color, ZOrder + 1);
			}
		}
	}

	bool UListBox::HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		if (!IsHitTestable()) {
			return false;
		}

		const Int32 Index{HitTestItem(AllocatedRect, PointerPosition)};

		if (Index < 0) {
			return false;
		}

		SetSelectedIndex(Index);

		return true;
	}

	bool UListBox::HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		if (!IsHitTestable()) {
			return false;
		}

		mPressedIndex = HitTestItem(AllocatedRect, PointerPosition);

		return mPressedIndex >= 0;
	}

	bool UListBox::HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		const Int32 Pressed{mPressedIndex};
		mPressedIndex = -1;

		if (!IsHitTestable() || Pressed < 0) {
			return false;
		}

		if (HitTestItem(AllocatedRect, PointerPosition) != Pressed) {
			return false;
		}

		SetSelectedIndex(Pressed);
		Confirm();

		return true;
	}

}
