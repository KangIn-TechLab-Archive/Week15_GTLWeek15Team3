#pragma once

#include "Core/Math/FTransform.h"
#include "CoreUObject/TObjectRef.h"

namespace Asset { class UAnimSequence; }

namespace Engine {
	class ACharacter;
	class UBoxComponent;
	class UStaticMeshComponent;

	// One clock, supplied by the caller, drives both the attached props and capsule.
	class FHunterPose {
	public:
		bool Init(ACharacter& Character);
		bool Play(int Motion, bool Hammer = false);
		void PlayGrabbedPose();
		void TickGrabbedPose(float DeltaTime);
		void EndGrabbedPose();
		bool BeginGroundDeath();
		bool TickGroundDeath(float Dt);
		void EndGroundDeath();
		float DeathFrame() const { return mGroundDeath ? static_cast<float>(mDeathFrame) : -1.f; }
		void Sample(float Time, bool Move);
		float Length() const;
		const Asset::UAnimSequence* Sequence() const;
		UBoxComponent* BladeBox() const;
		void Blade(FVector& Base, FVector& Tip) const;
		bool BeginPreview(ACharacter& Character);
		void TickPreview(float DeltaTime);
		bool IsPreview() const { return mPreview; }
		static Core::FString AssetFolder();

	private:
		static constexpr int GrabbedMotion = -2;
		void PlaceDeathProp(int Index, const char* Name);
		bool mGroundDeath{}, mDeathReady{};
		double mDeathFrame{};
		FTransform mDeathActor, mDeathMesh;
		float mDeathLift[215]{};
		FVector mDeathOrigins[3]{};
		CoreUObject::TObjectRef<UStaticMeshComponent> mDeathProps[3];
		void Attach(float Frame);
		FTransform BonePose(Index_t Bone) const;
		ACharacter* mCharacter{}; // containing character
		CoreUObject::TObjectRef<UBoxComponent> mBladeBox;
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
