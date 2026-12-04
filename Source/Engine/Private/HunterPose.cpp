#include "Engine/HunterPose.h"
#include "Asset/FAssetManager.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Asset/USkeleton.h"
#include "Core/Log/Log.h"
#include "Core/Math/FRotator.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/ACharacter.h"
#include "Engine/Collision/FHitResult.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/USpringArmComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>

namespace Engine {
	namespace {
		DEFINE_LOG_CATEGORY_STATIC(LogHunterPose, Log, All);

		Core::FString Setting(const char* Name) {
			char Value[64]{};
			size_t Length{};
			return getenv_s(&Length, Value, sizeof(Value), Name) == 0 ? Value : "";
		}

		float Ramp(float Frame, float From, float To) {
			float T = std::clamp((Frame - From) / (To - From), 0.f, 1.f);
			return T*T*(3.f - 2.f*T);
		}

		// T084 is longer than the hunter. Pivot at the back strap to keep the
		// curved tip above the capsule's floor plane in low recovery poses.
		void LiftSaya(FTransform& Saya, float Floor) {
			const auto P = Saya.TransformPosition({.04f, .72f, 0.f});
			const auto V = Saya.TransformPosition({.413f, 2.506f, 0.f}) - P;
			const float Z = Floor + .13f * Saya.mScale.z - P.z;
			if (V.z >= Z || V.IsNearlyZero()) return;
			auto Axis = V.Cross({0.f, 0.f, 1.f}).Normalized();
			const float Angle = std::asin(std::clamp(Z / V.Length(), -1.f, 1.f))
				- std::asin(std::clamp(V.z / V.Length(), -1.f, 1.f));
			const FQuat Lift{Axis, Angle};
			Saya.mLocation = P + Lift.RotateVector(Saya.mLocation - P);
			Saya.mRotation = Lift * Saya.mRotation;
		}
	}

	Core::FString FHunterPose::AssetFolder() {
		return Setting("MACAW_HUNTER_CACHE") == "LocalHunterV2" ? "LocalHunterV2/" : "LocalHunter/";
	}

	bool FHunterPose::Init(ACharacter& Character) {
		if (mCharacter) return mCharacter == &Character && mSequence.Get();
		auto* Mesh = Character.GetMesh();
		auto* Assets = Character.GetWorld() ? Character.GetWorld()->GetAssets() : nullptr;
		if (!Mesh || !Assets || !Character.GetCapsuleComponent() || !Character.GetCharacterMovement()) return false;

		const auto Dir = AssetFolder();
		Core::FString Error;
		auto* Skeleton = Assets->LoadSkeleton(Dir+"Hunter_Skeleton.masset", Error);
		if (!Skeleton || !Assets->LoadSkeletalMesh(Dir+"Hunter.masset", Error)
			|| !Assets->LoadMesh(Dir+"LS_Swd015.masset", Error)
			|| !Assets->LoadMesh(Dir+"LS_Saya015.masset", Error)
			|| !Assets->LoadAnimSequence(Dir+"plw_LongSword_100_001.masset", Error)) {
			MACAW_LOG(LogHunterPose, Warning, "Hunter assets unavailable: {}", Error);
			return false;
		}

		const auto& Bones = Skeleton->GetBones();
		auto Find = [&](const char* Name) -> Index_t {
			for (Index_t I = 0; I < Bones.size(); ++I) if (Bones[I].GetName() == Name) return I;
			return InvalidIndex;
		};
		mCog = Find("Cog");
		mLeft = Find("L_Weapon_00");
		mRight = Find("R_Weapon_00");
		mWrist = Find("R_Arm_03");
		mSpine = Find("Spine_01");
		if (mCog == InvalidIndex || mLeft == InvalidIndex || mRight == InvalidIndex ||
			mWrist == InvalidIndex || mSpine == InvalidIndex || Bones[0].GetParentIndex() != -1 ||
			(mCog != 0 && Bones[mCog].GetParentIndex() != 0)) return false;

		Mesh->SetAnimClass("");
		Mesh->SetCollisionEnabled(false);
		Mesh->SetSkeletonPath("");
		if (!Mesh->SetMeshPath(Dir+"Hunter.masset") || !Mesh->SetSkeletonPath(Dir+"Hunter_Skeleton.masset")) return false;
		auto Transform = Character.GetActorTransform();
		Transform.mLocation.z -= Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
		Transform.mRotation *= FQuat{FRotator{0.f, -90.f, 0.f}}; // source +Y -> capsule +X
		Mesh->SetTransform(Transform);
		Mesh->SetSingleNodeRootMotionMode(ERootMotionMode::NoRootMotionExtraction);
		Mesh->SetApplyRootMotionToActor(false);
		Mesh->GetPrimaryComponentTick().SetTickEnabled(false);

		auto Prop = [&](const char* Name) -> UStaticMeshComponent* {
			auto Component = CoreUObject::NewObject<UStaticMeshComponent>();
			auto* Raw = Component.get();
			Raw->SetName(Name);
			Raw->SetCollisionEnabled(false);
			if (!Character.AddComponent(std::move(Component))) return nullptr;
			Raw->SetAttachParent(Mesh);
			return Raw->SetMeshPath(Dir+Name+".masset") ? Raw : nullptr;
		};
		mWeapon = Prop("LS_Swd015");
		mSaya = Prop("LS_Saya015");
		if (!mWeapon || !mSaya) return false;
		mCharacter = &Character;
		return Play(1);
	}

	bool FHunterPose::Play(int Motion, bool Hammer) {
		if (!mCharacter || !mWeapon || !mSaya) return false;
		const auto Dir = AssetFolder();
		const auto ID = Motion == -1 ? "fbc_Damage_001_001" :
			std::format("plw_{}_100_{:03}", Hammer ? "Hammer" : "LongSword", Motion);
		Core::FString Error;
		auto* Sequence = mCharacter->GetWorld()->GetAssets()->LoadAnimSequence(Dir+ID+".masset", Error);
		if (!Sequence || !Sequence->IsValid() || Sequence->IsRootLockForced()) {
			MACAW_LOG(LogHunterPose, Warning, "Cannot sample {}: {}", ID, Error);
			return false;
		}
		if (Hammer != mHammer) {
			if (!mWeapon->SetMeshPath(Dir+(Hammer ? "Ham054.masset" : "LS_Swd015.masset"))) return false;
			mSaya->SetHiddenInGame(Hammer);
		}
		mMotion = Motion;
		mSequence = Sequence;
		mHammer = Hammer;
		auto* Mesh = mCharacter->GetMesh();
		Mesh->PlayAnimation(Sequence, false);
		Mesh->GetAnimInstance()->GetReferencePose(mPose);
		mTime = 0;
		Sample(0, false); // New clips often have nonzero first-frame offsets.
		return true;
	}

	float FHunterPose::Length() const { return mSequence ? float(mSequence->GetPlayLength()) : 0.f; }
	const Asset::UAnimSequence* FHunterPose::Sequence() const { return mSequence.Get(); }

	void FHunterPose::Sample(float Time, bool Move) {
		if (!mSequence || !mWeapon || !mSaya) return;
		Time = std::clamp(Time, 0.f, Length());
		auto* Mesh = mCharacter->GetMesh();
		Mesh->GetAnimInstance()->EvaluateSequence(*mSequence, Time, false, mPose);
		// Accept both original Cog motion and a cache with XY already moved to RiseRoot.
		FVector XY = mCog == 0 ? mPose[0].mLocation : mPose[0].TransformPosition(mPose[mCog].mLocation);
		XY.z = 0;
		if (Move && Time > mTime) {
			auto* Movement = mCharacter->GetCharacterMovement();
			auto Delta = Mesh->GetTransform().TransformVector(XY - mLastXY);
			FHitResult Hit;
			Movement->SafeMoveUpdatedComponent(Delta, mCharacter->GetActorTransform().mRotation, true, Hit);
			if (mPreview) {
				mRequested += Delta;
				if (Hit.mBlockingHit) mBlocked += Delta.Length() * (1.f - Hit.mTime);
			}
		}
		mTime = Time;
		mLastXY = XY;
		Core::TArray<FMatrix> Matrices;
		Matrices.reserve(mPose.size());
		auto Root = mPose[0];
		Root.mLocation -= XY;
		Matrices.push_back(Root.ToMatrix());
		for (Index_t I = 1; I < mPose.size(); ++I) Matrices.push_back(mPose[I].ToMatrix());
		Mesh->SetAnimatedLocalPose(std::move(Matrices));
		Attach(Time * 60.f);
	}

	void FHunterPose::Attach(float Frame) {
		auto* Mesh = mCharacter->GetMesh();
		FTransform L, R, Back;
		if (!Mesh->GetBoneWorldTransform(mLeft, L) || !Mesh->GetBoneWorldTransform(mRight, R)
			|| !Mesh->GetBoneWorldTransform(mSpine, Back)) return;
		// Bone scales include cm->m. Props are already meters, +Y along the handle.
		L.mScale = R.mScale = Back.mScale = Mesh->GetTransform().mScale;
		if (mHammer) {
			FTransform Wrist;
			if (Mesh->GetBoneWorldTransform(mWrist, Wrist)) {
				// Grip center measured in right wrist space at 105f115. Keep left pivot.
				Wrist.mScale = L.mScale;
				const auto Palm = Wrist.TransformPosition({-.09409f, .02259f, -.03575f});
				const auto D = L.InverseTransformPosition(Palm).Normalized();
				if (D.y > .98f) L.mRotation *= FQuat{D.z, 0.f, -D.x, 1.f+D.y}.Normalized();
			}
			mWeapon->SetTransform(L);
			return;
		}

		// Relative socket measured at LS003 frame 65. Add 9cm for shoulder armor.
		Back.mLocation = Back.TransformPosition({-.46978f, -.33025f, .51016f});
		Back.mRotation *= FQuat{-.664765f, -.272493f, -.221795f, .659273f}.Normalized();
		LiftSaya(Back, Mesh->GetTransform().mLocation.z);
		float Right = 0, HandSaya = 0;
		switch (mMotion) {
		case 151: Right = 1; HandSaya = Ramp(Frame, 12, 26); break;
		case 152: Right = HandSaya = 1; break;
		case 153: Right = HandSaya = 1 - Ramp(Frame, 12, 35); break;
		case 154: Right = 1 - Ramp(Frame, 35, 43); HandSaya = 1 - Ramp(Frame, 13, 21); break;
		case 155: Right = 1 - Ramp(Frame, 46, 54); HandSaya = 1 - Ramp(Frame, 16, 24); break;
		}
		auto Sword = L.Blend(R, Right);
		if (mMotion == 109) Sword = Sword.Blend(Back, Ramp(Frame, 109, 121));
		mWeapon->SetTransform(Sword);
		mSaya->SetTransform(Back.Blend(L, HandSaya));
	}

	void FHunterPose::Blade(FVector& Base, FVector& Tip) const {
		if (!mWeapon) { Base = Tip = {}; return; }
		const auto& T = mWeapon->GetTransform();
		Base = T.TransformPosition({0.f, .21f, 0.f});
		Tip = T.TransformPosition({.371f, 2.462f, 0.f});
	}

	bool FHunterPose::BeginPreview(ACharacter& Character) {
		if (Setting("MACAW_HUNTER_PREVIEW") != "1" || !Init(Character)) return false;
		mPreview = true;
		Character.GetCapsuleComponent()->SetHiddenInGame(true);
		if (auto* Boom = Character.GetCameraBoom()) {
			auto Yaw = Setting("MACAW_HUNTER_YAW");
			Boom->SetTargetArmLength(4.f);
			Boom->SetControlRotation(FRotator{-8.f, Character.GetActorTransform().GetRotator().yaw +
				(Yaw.empty() ? 115.f : float(std::atoi(Yaw.c_str()))), 0.f});
		}
		return true;
	}

	void FHunterPose::TickPreview(float DeltaTime) {
		if (!mPreview) return;
		const int N = ++mPreviewFrame;
		const int First = N >= 502 ? 502 : N >= 456 ? 456 : N >= 269 ? 269 : N >= 152 ? 152 : 1;
		if (First == N) {
			auto Pos = mCharacter->GetActorLocation();
			if (N > 1) {
				const auto D = Pos - mStart;
				MACAW_LOG(LogHunterPose, Log, "preview {} t={:.4f} requested=({:.4f},{:.4f}) capsule=({:.4f},{:.4f}) blocked={:.5f} max Cog XY residual={:.6f} m",
					mMotion, mTime, mRequested.x, mRequested.y, D.x, D.y, mBlocked, mResidual);
			}
			mStart = Pos;
			mRequested = {};
			mResidual = mBlocked = 0;
			const int Motion = N == 1 ? 101 : N == 152 ? 105 : N == 502 ? 1 : 147;
			if (!Play(Motion, N == 152)) {
				MACAW_LOG(LogHunterPose, Error, "preview failed at frame {}", N);
				mPreview = false;
				return;
			}
			MACAW_LOG(LogHunterPose, Log, "preview frame={} motion={} switch jump={:.6f} m",
				N, Motion, (mCharacter->GetActorLocation() - Pos).Length());
		}
		Sample(float(N-First)/60.f, First != 502);
		FTransform Cog;
		if (mCharacter->GetMesh()->GetBoneWorldTransform(mCog, Cog)) {
			auto D = Cog.mLocation - mCharacter->GetActorLocation();
			D.z = 0;
			mResidual = std::max(mResidual, D.Length());
		}
		if (auto* Boom = mCharacter->GetCameraBoom()) {
			Boom->SetTargetOffset({});
			Boom->UpdateDesiredArmLocation(DeltaTime);
			if (auto* Camera = mCharacter->GetFollowCamera()) {
				auto* World = mCharacter->GetWorld();
				if (World->GetActiveCamera() != Camera) World->SetActiveCamera(Camera);
			}
		}
	}
}
