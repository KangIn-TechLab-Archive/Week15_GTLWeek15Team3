#pragma once

#include "Core/Math/FTransform.h"
#include "CoreUObject/TObjectRef.h"
#include <memory>

namespace Asset { class UAnimSequence; }

namespace Engine {
	class ACharacter;
	class AActor;
	class UBoxComponent;
	class UStaticMeshComponent;

	// One clock, supplied by the caller, drives both the attached props and capsule.
	class FHunterPose {
	public:
		bool Init(ACharacter& Character);
		bool Play(int Motion, bool Hammer = false);
		// The ability samples frame zero after aim and hit windows are ready.
		bool BeginAbility(const class GA_HunterMove& Ability, int Motion, bool Hammer);
		void LimitBlend(double FirstContact);
		bool Walk(bool Hammer, FVector Velocity, float Dt, bool Enter);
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
		void BeginKickLift();
		void RememberKickTarget(AActor* Target);
		void AimPlunge();
		float LandingTime() const { return Length()<.45f?Length():.45f; }
		auto KickTarget() const { return mKickTarget; }
		void EndKickLift();
		UBoxComponent* BladeBox() const;
		UBoxComponent* KickBox() const;
		UBoxComponent* HammerBox() const;
		bool GetHammerHeadWorldLocation(FVector& Location) const;
		void Blade(FVector& Base, FVector& Tip) const;
		bool BeginPreview(ACharacter& Character);
		void TickPreview(float DeltaTime);
		bool IsPreview() const { return mPreview; }
		static Core::FString AssetFolder();
		// 기본 자세(태도는 왼손, 칼집은 등)에서 Hunter 스켈레탈 메시의 태도·칼집 월드 변환. 컷씬 대역처럼 FHunterPose 없이 움직이는 메시용
		static bool StanceProps(const class USkeletalMeshComponent& Mesh, FTransform& Sword, FTransform& Saya);

	private:
		bool BeginClip(int Motion, bool Hammer, bool SampleStart, bool Locomotion = false);
		struct FOutputNode;
		void ApplySample(float Time, bool Move, bool Locomotion = false);
		void CorrectAndBlend(float Time, bool Move);
		void LoadGraph(bool Hammer);
		void SelectClipState();
		struct FAnimNode_SequencePlayer* mClipPlayer{};
		bool mGraphHammer{};
		std::shared_ptr<class UAnimGraphInstance> mGraph;
		struct FAnimNode_BlendSpacePlayer* mWalkPlayer{};
		bool mMoving{};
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
		CoreUObject::TObjectRef<UBoxComponent> mBladeBox, mKickBox, mHammerBox;
		CoreUObject::TObjectRef<UStaticMeshComponent> mWeapon, mSaya;
		CoreUObject::TObjectRef<Asset::UAnimSequence> mSequence;
		Core::TArray<FTransform> mPose, mBlendFrom;
		FTransform mGripAtTransfer, mSwordOffset, mSayaOffset;
		FQuat mPreviousFacing;
		bool mCaptureOffsets{};
		Index_t mCog{}, mLeft{}, mRight{}, mSpine{}, mWrist{};
		FVector mLastXY{};
		void MoveWireVertical(float Time);
		bool mWireAirborne{};
		CoreUObject::TObjectRef<AActor> mKickTarget;
		float mLaunchZ{},mLaunchFloorZ{},mRootAtHit{},mKickRoot{},mApexZ{};
		float mTime{};
		float mBlendFrames{};
		int mMotion{};
		bool mHammer{}, mPreview{};
		int mPreviewFrame{};
		FVector mStart{}, mRequested{};
		float mResidual{}, mBlocked{};
	};
}
