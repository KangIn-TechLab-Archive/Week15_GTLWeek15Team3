#pragma once

#include "Core/Math/FVector4.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/UI/EProgressBarFillType.h"
#include "Engine/UI/UWidget.h"
#include "UProgressBar.generated.h"

namespace Asset {
	class UTexture2D;
}

namespace Engine {

	// 진행 비율을 막대 형태로 시각화하는 프로그레스 바 위젯
	UCLASS()
	class UProgressBar : public Engine::UWidget {
		GENERATED_BODY()

	public:
		UProgressBar();
		~UProgressBar() override;

	public:
		float GetPercent() const;
		bool SetPercent(float Percent);

		// 보간 목표 비율을 지정해 프레임마다 부드럽게 추적
		float GetTargetPercent() const;
		bool SetTargetPercent(float Percent);

		// 보간 없이 표시 비율과 목표 비율을 즉시 설정
		bool SetPercentImmediate(float Percent);

		Engine::EProgressBarFillType GetFillType() const;
		bool SetFillType(Engine::EProgressBarFillType FillType);

		float GetSmoothInterpSpeed() const;
		bool SetSmoothInterpSpeed(float Speed);

		const FVector4& GetBackgroundColor() const;
		bool SetBackgroundColor(const FVector4& Color);

		const FVector4& GetFillColor() const;
		bool SetFillColor(const FVector4& Color);

		const FVector4& GetBorderColor() const;
		bool SetBorderColor(const FVector4& Color);

		float GetBorderThickness() const;
		bool SetBorderThickness(float Thickness);

		// 텍스처를 지정하면 단색 대신 이미지로 그림. 채움 텍스처는 비율만큼 UV를 잘라 늘어나지 않게 표시
		Asset::UTexture2D* GetBackgroundTexture() const;
		void SetBackgroundTexture(Asset::UTexture2D* Texture);
		Asset::UTexture2D* GetFillTexture() const;
		void SetFillTexture(Asset::UTexture2D* Texture);

		// 액체 채움 효과: 아래에서 위로 채울 때 수면이 출렁이고 값이 바뀌면 더 크게 흔들림 (채움 텍스처 전체를 셰이더로 잘라 그림)
		bool IsLiquidWave() const;
		bool SetLiquidWave(bool Enabled);
		float GetWaveAmplitude() const;
		bool SetWaveAmplitude(float Amplitude);

		void NativeTick(float DeltaTime) override;
		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;

	private:
		UPROPERTY(Edit, Serialize, Category = "Progress", Getter = GetPercent, Setter = SetPercent)
		float mPercent{};

		UPROPERTY(Edit, Serialize, Category = "Progress", Getter = GetFillType, Setter = SetFillType)
		Engine::EProgressBarFillType mFillType{Engine::EProgressBarFillType::LeftToRight};

		UPROPERTY(Edit, Serialize, Category = "Progress", Getter = GetSmoothInterpSpeed, Setter = SetSmoothInterpSpeed)
		float mSmoothInterpSpeed{8.0f};

		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetBorderThickness, Setter = SetBorderThickness)
		float mBorderThickness{2.0f};

		UPROPERTY(Edit, Serialize, Category = "Effect", Getter = IsLiquidWave, Setter = SetLiquidWave)
		bool mLiquidWave{false};

		// 평상시 물결 높이 (채움 영역 높이 대비 비율)
		UPROPERTY(Edit, Serialize, Category = "Effect", Getter = GetWaveAmplitude, Setter = SetWaveAmplitude)
		float mWaveAmplitude{0.015f};

		float mWaveTime{};
		float mSlosh{};
		float mLastPercent{};

		float mTargetPercent{};
		FVector4 mBackgroundColor{0.10f, 0.12f, 0.16f, 0.92f};
		FVector4 mFillColor{0.20f, 0.72f, 0.95f, 1.0f};
		FVector4 mBorderColor{0.35f, 0.45f, 0.58f, 0.95f};
		CoreUObject::TObjectRef<Asset::UTexture2D> mBackgroundTexture{};
		CoreUObject::TObjectRef<Asset::UTexture2D> mFillTexture{};
	};

}
