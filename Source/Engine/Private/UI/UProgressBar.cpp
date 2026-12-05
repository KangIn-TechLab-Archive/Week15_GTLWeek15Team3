#include "Engine/UI/UProgressBar.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	UProgressBar::UProgressBar() = default;

	UProgressBar::~UProgressBar() = default;

	float UProgressBar::GetPercent() const {
		return mPercent;
	}

	bool UProgressBar::SetPercent(float Percent) {
		return SetPercentImmediate(Percent);
	}

	float UProgressBar::GetTargetPercent() const {
		return mTargetPercent;
	}

	bool UProgressBar::SetTargetPercent(float Percent) {
		if (!std::isfinite(Percent)) {
			return false;
		}

		mTargetPercent = std::clamp(Percent, 0.0f, 1.0f);

		if (mSmoothInterpSpeed <= 0.0f) {
			mPercent = mTargetPercent;
		}

		return true;
	}

	bool UProgressBar::SetPercentImmediate(float Percent) {
		if (!std::isfinite(Percent)) {
			return false;
		}

		const float Clamped{std::clamp(Percent, 0.0f, 1.0f)};
		mLastPercent = Clamped;
		mPercent = Clamped;
		mTargetPercent = Clamped;

		return true;
	}

	Engine::EProgressBarFillType UProgressBar::GetFillType() const {
		return mFillType;
	}

	bool UProgressBar::SetFillType(Engine::EProgressBarFillType FillType) {
		mFillType = FillType;

		return true;
	}

	float UProgressBar::GetSmoothInterpSpeed() const {
		return mSmoothInterpSpeed;
	}

	bool UProgressBar::SetSmoothInterpSpeed(float Speed) {
		if (!std::isfinite(Speed) || Speed < 0.0f) {
			return false;
		}

		mSmoothInterpSpeed = Speed;

		return true;
	}

	const FVector4& UProgressBar::GetBackgroundColor() const {
		return mBackgroundColor;
	}

	bool UProgressBar::SetBackgroundColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mBackgroundColor = Color;

		return true;
	}

	const FVector4& UProgressBar::GetFillColor() const {
		return mFillColor;
	}

	bool UProgressBar::SetFillColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mFillColor = Color;

		return true;
	}

	const FVector4& UProgressBar::GetBorderColor() const {
		return mBorderColor;
	}

	bool UProgressBar::SetBorderColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mBorderColor = Color;

		return true;
	}

	Asset::UTexture2D* UProgressBar::GetBackgroundTexture() const {
		return CoreUObject::Cast<Asset::UTexture2D>(mBackgroundTexture.Get());
	}

	void UProgressBar::SetBackgroundTexture(Asset::UTexture2D* Texture) {
		mBackgroundTexture = Texture;
	}

	Asset::UTexture2D* UProgressBar::GetFillTexture() const {
		return CoreUObject::Cast<Asset::UTexture2D>(mFillTexture.Get());
	}

	void UProgressBar::SetFillTexture(Asset::UTexture2D* Texture) {
		mFillTexture = Texture;
	}

	float UProgressBar::GetBorderThickness() const {
		return mBorderThickness;
	}

	bool UProgressBar::SetBorderThickness(float Thickness) {
		if (!std::isfinite(Thickness) || Thickness < 0.0f) {
			return false;
		}

		mBorderThickness = Thickness;

		return true;
	}

	bool UProgressBar::IsLiquidWave() const {
		return mLiquidWave;
	}

	bool UProgressBar::SetLiquidWave(bool Enabled) {
		mLiquidWave = Enabled;

		return true;
	}

	float UProgressBar::GetWaveAmplitude() const {
		return mWaveAmplitude;
	}

	bool UProgressBar::SetWaveAmplitude(float Amplitude) {
		if (!std::isfinite(Amplitude) || Amplitude < 0.0f) {
			return false;
		}

		mWaveAmplitude = std::min(Amplitude, 0.2f);

		return true;
	}

	void UProgressBar::NativeTick(float DeltaTime) {
		Engine::UWidget::NativeTick(DeltaTime);

		if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f) {
			return;
		}

		if (mSmoothInterpSpeed <= 0.0f) {
			mPercent = mTargetPercent;
		} else {
			const float Diff{mTargetPercent - mPercent};

			if (std::fabs(Diff) <= 0.0005f) {
				mPercent = mTargetPercent;
			} else {
				const float Alpha{std::clamp(DeltaTime * mSmoothInterpSpeed, 0.0f, 1.0f)};
				mPercent = std::clamp(mPercent + Diff * Alpha, 0.0f, 1.0f);
			}
		}

		if (mLiquidWave) {
			// 시간은 위젯마다 따로 흘러 숨겨진 동안에는 멈춤. 값이 변한 만큼 출렁임을 키우고 서서히 가라앉힘
			mWaveTime = std::fmod(mWaveTime + DeltaTime, 1000.0f);
			mSlosh = std::min(mSlosh + std::fabs(mPercent - mLastPercent) * 0.6f, 0.06f);
			mSlosh *= std::exp(-DeltaTime * 2.2f);
		}

		mLastPercent = mPercent;
	}

	void UProgressBar::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered()) {
			return;
		}

		const float Opacity{EffectiveOpacity * GetRenderOpacity()};

		if (Opacity <= 0.0001f || AllocatedRect.mWidth <= 0.0f || AllocatedRect.mHeight <= 0.0f) {
			return;
		}

		const Int32 ZOrder{BaseZOrder + GetZOrder()};
		const float Border{std::min(mBorderThickness, std::min(AllocatedRect.mWidth, AllocatedRect.mHeight) * 0.5f)};

		// 외곽 테두리 사각형 출력
		if (Border > 0.0f && mBorderColor.w > 0.0001f) {
			const FVector4 BorderFinal{mBorderColor.x, mBorderColor.y, mBorderColor.z, mBorderColor.w * Opacity};
			OutDrawList.AddSolidRect(AllocatedRect, BorderFinal, ZOrder);
		}

		// 내부 배경 사각형 출력
		const Engine::FWidgetRect InnerRect{
			AllocatedRect.mX + Border,
			AllocatedRect.mY + Border,
			std::max(0.0f, AllocatedRect.mWidth - Border * 2.0f),
			std::max(0.0f, AllocatedRect.mHeight - Border * 2.0f)
		};

		if (InnerRect.mWidth <= 0.0f || InnerRect.mHeight <= 0.0f) {
			return;
		}

		if (mBackgroundColor.w > 0.0001f) {
			const FVector4 BgFinal{mBackgroundColor.x, mBackgroundColor.y, mBackgroundColor.z, mBackgroundColor.w * Opacity};

			if (Asset::UTexture2D* Texture{GetBackgroundTexture()}) {
				OutDrawList.AddTexturedRect(InnerRect, Texture, FVector4{0.0f, 0.0f, 1.0f, 1.0f}, BgFinal, ZOrder);
			} else {
				OutDrawList.AddSolidRect(InnerRect, BgFinal, ZOrder);
			}
		}

		// 진행률에 따라 채워진 막대 영역 계산 및 출력
		const float ClampedPercent{std::clamp(mPercent, 0.0f, 1.0f)};

		// 액체 채움: 사각형은 그대로 두고 셰이더가 수면 아래만 그림
		if (mLiquidWave && mFillType == Engine::EProgressBarFillType::BottomToTop) {
			if (ClampedPercent > 0.0001f && mFillColor.w > 0.0001f) {
				const FVector4 FillFinal{mFillColor.x, mFillColor.y, mFillColor.z, mFillColor.w * Opacity};
				// 가득 차거나 거의 비면 물결을 줄여 위아래 가장자리에서 튀지 않게 함
				const float Edge{std::clamp(std::min(ClampedPercent, 1.0f - ClampedPercent) * 10.0f, 0.0f, 1.0f)};
				const FVector4 Effect{1.0f, ClampedPercent, (mWaveAmplitude + mSlosh) * Edge, mWaveTime};
				OutDrawList.AddEffectRect(InnerRect, GetFillTexture(), FillFinal, Effect, ZOrder);
			}

			return;
		}

		if (ClampedPercent > 0.0001f && mFillColor.w > 0.0001f) {
			Engine::FWidgetRect FillRect{InnerRect};
			// 채움 텍스처는 보이는 영역만큼만 UV를 잘라 원본 비율 유지 (u0, v0, u1, v1)
			FVector4 FillUV{0.0f, 0.0f, 1.0f, 1.0f};

			if (mFillType == Engine::EProgressBarFillType::LeftToRight) {
				FillRect.mWidth = InnerRect.mWidth * ClampedPercent;
				FillUV.z = ClampedPercent;
			} else if (mFillType == Engine::EProgressBarFillType::RightToLeft) {
				FillRect.mWidth = InnerRect.mWidth * ClampedPercent;
				FillRect.mX = InnerRect.mX + (InnerRect.mWidth - FillRect.mWidth);
				FillUV.x = 1.0f - ClampedPercent;
			} else {
				FillRect.mHeight = InnerRect.mHeight * ClampedPercent;
				FillRect.mY = InnerRect.mY + (InnerRect.mHeight - FillRect.mHeight);
				FillUV.y = 1.0f - ClampedPercent;
			}

			const FVector4 FillFinal{mFillColor.x, mFillColor.y, mFillColor.z, mFillColor.w * Opacity};

			if (Asset::UTexture2D* Texture{GetFillTexture()}) {
				OutDrawList.AddTexturedRect(FillRect, Texture, FillUV, FillFinal, ZOrder);
			} else {
				OutDrawList.AddSolidRect(FillRect, FillFinal, ZOrder);
			}
		}
	}

}
