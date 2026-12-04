#pragma once

#include "Core/Math/FTransform.h"
#include "CoreUObject/TObjectRef.h"

namespace Asset { class UAnimSequence; }

namespace Engine {
	class ACharacter;
	class UStaticMeshComponent;

	// One clock, supplied by the caller, drives both the attached props and capsule.
	class FHunterPose {
	public:
		bool Init(ACharacter& Character);
		bool Play(int Motion, bool Hammer = false);
		void Sample(float Time, bool Move);
		float Length() const;
		const Asset::UAnimSequence* Sequence() const;
		void Blade(FVector& Base, FVector& Tip) const;
		bool BeginPreview(ACharacter& Character);
		void TickPreview(float DeltaTime);
		bool IsPreview() const { return mPreview; }
		static Core::FString AssetFolder();

	private:
		void Attach(float Frame);
		FTransform BonePose(Index_t Bone) const;
		ACharacter* mCharacter{}; // containing character
		CoreUObject::TObjectRef<UStaticMeshComponent> mWeapon, mSaya;
		CoreUObject::TObjectRef<Asset::UAnimSequence> mSequence;
		Core::TArray<FTransform> mPose, mBlendFrom;
		FTransform mGripAtTransfer, mSwordOffset, mSayaOffset;
		FQuat mPreviousFacing;
		bool mCaptureOffsets{};
		Index_t mCog{}, mLeft{}, mRight{}, mSpine{}, mWrist{};
		FVector mLastXY{};
		float mTime{};
		int mMotion{};
		bool mHammer{}, mPreview{};
		int mPreviewFrame{};
		FVector mStart{}, mRequested{};
		float mResidual{}, mBlocked{};
	};
}
