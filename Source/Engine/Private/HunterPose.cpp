#include "Engine/Component/UBoxComponent.h"
#include "Engine/ATestCharacter.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/HunterPose.h"
#include "Asset/FAssetManager.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Engine/Animation/UAnimGraphInstance.h"
#include "Engine/Animation/FAnimNode_BlendSpacePlayer.h"
#include "Engine/Animation/FAnimNode_TwoWayBlend.h"
#include "Engine/Animation/FAnimNode_SequencePlayer.h"
#include "Engine/AbilitySystem/GA_Yado.h"
#include "Asset/USkeleton.h"
#include "Asset/UStaticMesh.h"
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
#include "PhysicsRuntime/FBodyInstance.h"
#include "PhysicsRuntime/FPhysicsScene.h"
#include <fstream>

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

		const FVector SayaTip{.413f, 2.506f, 0.f}, SwordTip{.371f, 2.462f, 0.f};
		const FVector Strap{.04f, .72f, 0.f}, Grip{.03f, .55f, 0.f};
		// Neither input advances a sequence or emits events. The incoming
		// sample already consumed the ability's root displacement at this time.
		struct FSampledPose final : FAnimNode_Base {
			const Core::TArray<FTransform>& Bones;
			explicit FSampledPose(const Core::TArray<FTransform>& In) : Bones(In) {}
			const Core::FString& GetNodeType() const override {
				static const Core::FString Type{"Hunter Sample"};
				return Type;
			}
			void Evaluate(FPoseContext& Out) override { Out.mPose = Bones; }
		};

		FQuat Tilt(const FVector& V, float Z) {
			if (V.z >= Z || V.IsNearlyZero()) return {};
			auto Axis = V.Cross({0.f, 0.f, 1.f}).Normalized();
			const float Angle = std::asin(std::clamp(Z / V.Length(), -1.f, 1.f))
				- std::asin(std::clamp(V.z / V.Length(), -1.f, 1.f));
			return FQuat{Axis, Angle};
		}

		void LiftProp(FTransform& Prop, const FVector& Pivot, const FVector& Tip, float Height) {
			const auto P = Prop.TransformPosition(Pivot);
			const auto Lift = Tilt(Prop.TransformPosition(Tip) - P, Height - P.z);
			Prop.mLocation = P + Lift.RotateVector(Prop.mLocation - P);
			Prop.mRotation = Lift * Prop.mRotation;
		}

		// Frame of contact with the left hand. Hold this socket relative to
		// the spine during transfer so the subsequent swing cannot flip the saya.
		int GripFrame(int Motion) {
			switch (Motion) {
			case 151: return 18;
			case 154: return 13;
			case 155: return 20;
			default: return 0;
			}
		}
	}

	bool FHunterPose::StanceProps(const USkeletalMeshComponent& Mesh, FTransform& Sword, FTransform& Saya) {
		FTransform Back;
		if (!Mesh.GetBoneWorldTransform(Mesh.GetBoneIndex("L_Weapon_00"), Sword) ||
			!Mesh.GetBoneWorldTransform(Mesh.GetBoneIndex("Spine_01"), Back)) return false;
		// Attach의 Right = HandSaya = 0 경로와 같은 소켓과 바닥 보정
		Sword.mScale = Back.mScale = Mesh.GetTransform().mScale;
		Saya = Back;
		Saya.mLocation = Back.TransformPosition({-.46978f, -.33025f, .51016f});
		Saya.mRotation *= FQuat{-.664765f, -.272493f, -.221795f, .659273f}.Normalized();
		LiftProp(Saya, Strap, SayaTip, Mesh.GetTransform().mLocation.z + .13f * Saya.mScale.z);
		return true;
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
		if (auto* Pawn=CoreUObject::Cast<ATestCharacter>(&Character)) {
			auto Box=CoreUObject::NewObject<UBoxComponent>();
			auto* Raw=Box.get();
			Raw->SetName("HunterBladeBox");
			Raw->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
			Raw->SetDrawOnlyIfSelected(true);
			Raw->SetHiddenInGame(true);
			Raw->SetBoxExtent(Pawn->BladeHalfExtent);
			if (!Character.AddComponent(std::move(Box)) || !Raw->SetAttachParent(mWeapon.Get())) return false;
			const auto& R=Pawn->BladePitchYawRoll;
			auto T=mWeapon->GetTransform();
			T.mLocation=T.TransformPosition(Pawn->BladeCenter);
			T.mRotation*=FQuat{FRotator{R.x,R.y,R.z}};
			Raw->SetTransform(T);
			mBladeBox=Raw;
			auto Kick=CoreUObject::NewObject<UBoxComponent>();
			auto* Foot=Kick.get();
			Foot->SetName("HunterKickBox");
			Foot->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
			Foot->SetDrawOnlyIfSelected(true);
			Foot->SetHiddenInGame(true);
			Foot->SetBoxExtent({.665f,.60f,.30f});
			if (!Character.AddComponent(std::move(Kick)) || !Foot->SetAttachParent(Character.GetRootComponent())) return false;
			auto K=Character.GetActorTransform();
			K.mScale={1,1,1};
			K.mLocation+=K.mRotation.ForwardVector()*.6f;
			Foot->SetTransform(K);
			mKickBox=Foot;
			auto Hammer=CoreUObject::NewObject<UBoxComponent>();
			auto* Head=Hammer.get();
			Head->SetName("HunterHammerBox");
			Head->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
			Head->SetDrawOnlyIfSelected(true);
			Head->SetHiddenInGame(true);
			if (!Character.AddComponent(std::move(Hammer)) || !Head->SetAttachParent(mWeapon.Get())) return false;
			mHammerBox=Head;
		}
		mCharacter = &Character;
		auto* Death = Assets->LoadAnimSequence(Dir+"plc_Damage_001_134.masset", Error);
		std::ifstream Data(Assets->GetContentRoot()/Dir/"Death134.dat");
		for (float& Lift : mDeathLift) Data >> Lift;
		for (auto& P : mDeathOrigins) Data >> P.x >> P.y >> P.z;
		mDeathReady = Data && Death && Death->IsValid() && !Death->IsRootLockForced()
			&& std::abs(Death->GetPlayLength()-214./60.) < .0001;
		if (!mDeathReady) MACAW_LOG(LogHunterPose, Warning, "Missing or invalid Hunter death 134 assets");
		return Play(1);
	}

	void FHunterPose::PlaceDeathProp(int Index, const char* Name) {
		auto* Scene = mCharacter->GetWorld()->GetPhysicsScene();
		auto* Original = Index == 1 ? mSaya.Get() : mWeapon.Get();
		if (!Scene || !Scene->IsInitialized() || !Original->GetStaticMesh()) return;
		auto T = mDeathMesh;
		T.mLocation = mDeathMesh.TransformPosition(mDeathOrigins[Index]);
		const auto& Bounds = Original->GetStaticMesh()->GetBounds();
		const auto Lo = Bounds.mMinimum, Hi = Bounds.mMaximum;
		// Overlapping columns cover the footprint. Require flat support at the
		// entry plane and reject obstacles above it; unknown terrain stays hidden.
		const int Nx = std::max(1, int(std::ceil((Hi.x-Lo.x)/.10f)));
		const int Ny = std::max(1, int(std::ceil((Hi.y-Lo.y)/.10f)));
		if (Nx > 64 || Ny > 64) return;
		for (int X=0; X<=Nx; ++X) for (int Y=0; Y<=Ny; ++Y) {
			auto P = T.TransformPosition({std::lerp(Lo.x,Hi.x,float(X)/Nx),
				std::lerp(Lo.y,Hi.y,float(Y)/Ny),Hi.z});
			P.z += .12f;
			const float Height = P.z-mDeathMesh.mLocation.z;
			PhysicsRuntime::FBodySweepHit Hit{};
			if (!Scene->SweepSphere(P,{0,0,-Height},Core::FLength::FromBase(.08f),Hit,
				[this](const PhysicsRuntime::FBodyInstance& Body) {
					auto* C = Body.GetOwnerComponent();
					return C && C->GetOwner()==mCharacter;
				}) || std::abs(Hit.mDistance.GetBase()-(Height-.08f)) > .004f) return;
		}
		auto Copy = CoreUObject::NewObject<UStaticMeshComponent>();
		auto* Raw = Copy.get();
		Raw->SetCollisionEnabled(false);
		if (!mCharacter->AddComponent(std::move(Copy))) return;
		if (!Raw->SetMeshPath(AssetFolder()+Name+".masset")) {
			mCharacter->RemoveComponent(Raw);
			return;
		}
		Raw->SetTransform(T);
		mDeathProps[Index] = CoreUObject::MakeObjectRef(Raw);
	}

	bool FHunterPose::BeginGroundDeath() {
		if (mGroundDeath) return true;
		if (!mDeathReady) return false;
		mDeathActor = mCharacter->GetActorTransform();
		mDeathMesh = mCharacter->GetMesh()->GetTransform();
		mDeathFrame = 0;
		if (!Play(-134,mHammer)) return false;
		mGroundDeath = true;
		mCharacter->GetCharacterMovement()->SetMovementMode(EMovementMode::None);
		mWeapon->SetHiddenInGame(true);
		mSaya->SetHiddenInGame(true);
		if (mHammer) PlaceDeathProp(2,"Ham054");
		else {
			PlaceDeathProp(0,"LS_Swd015");
			PlaceDeathProp(1,"LS_Saya015");
		}
		return true;
	}

	bool FHunterPose::TickGroundDeath(float Dt) {
		if (!mGroundDeath) return false;
		mCharacter->SetActorTransform(mDeathActor);
		if (mDeathFrame < 214.) {
			mDeathFrame = std::min(214.,mDeathFrame+std::max(0.f,Dt)*60.);
			Sample(float(mDeathFrame/60.),false);
		}
		return true;
	}

	void FHunterPose::EndGroundDeath() {
		if (!mGroundDeath) return;
		mGroundDeath = false;
		for (auto& Prop : mDeathProps) {
			if (Prop) mCharacter->RemoveComponent(Prop.Get());
			Prop = {};
		}
		mCharacter->GetCharacterMovement()->SetMovementMode(EMovementMode::Walking);
		mWeapon->SetHiddenInGame(false);
		mSaya->SetHiddenInGame(mHammer);
		Play(1,mHammer);
	}

	void FHunterPose::PlayGrabbedPose() {
		if (mMotion != GrabbedMotion) Play(GrabbedMotion, mHammer);
	}

	void FHunterPose::TickGrabbedPose(float DeltaTime) {
		if (DeltaTime <= 0.f || Length() <= 0.f) return;
		if (mMotion == GrabbedMotion) Sample(std::fmod(mTime + DeltaTime, Length()), false);
		else if (mMotion == -1) Sample(mTime + DeltaTime, false);
	}

	void FHunterPose::EndGrabbedPose() {
		if (mMotion == GrabbedMotion) Play(-1, mHammer);
	}

	bool FHunterPose::Play(int Motion, bool Hammer) {
		// Impact can apply stun while the grab still owns the pose.
		if (Motion == -1 && mMotion == GrabbedMotion) {
			auto* Pawn = CoreUObject::Cast<ATestCharacter>(mCharacter);
			if (Pawn && Pawn->IsGrabbed()) return false;
		}
		return BeginClip(Motion, Hammer, true);
	}

	bool FHunterPose::BeginAbility(const GA_HunterMove& Ability, int Motion, bool Hammer) {
		if (!BeginClip(Motion, Hammer, false)) return false;
		if (Motion >= 10 && Motion <= 13) mBlendFrames = 4.f;
		else if (dynamic_cast<const GA_GrajiCharge*>(&Ability)) mBlendFrames = 6.f;
		return true;
	}

	void FHunterPose::LimitBlend(double FirstContact) {
		// Preserve both endpoints of the first sweep, including early spin hits.
		mBlendFrames = std::min(mBlendFrames, std::max(0.f, float(FirstContact * 60.) - 1.f));
	}

	namespace {
		FAnimNode_Base* StateNode(FAnimNode_Base* Machine, const char* Name) {
			if (!Machine) return nullptr;
			Core::TArray<FAnimNodePoseInput> States;
			Machine->GetPoseInputs(States);
			for (const auto& State : States)
				if (State.mName == Name) return State.mLink->mLinkedNode;
			return nullptr;
		}

		// External clock: Evaluate only. Never advance a second notify/root track.
		void SeekPose(FAnimNode_SequencePlayer& Player, const Asset::UAnimSequence* Clip,
			double At, FAnimNode_Base& Root, FPoseContext& Out) {
			Player.mSequence = Clip;
			Player.mLoop = false;
			Player.SetAccumulatedTime(At);
			Root.Evaluate(Out);
		}
	}

	void FHunterPose::LoadGraph(bool Hammer) {
		if (mGraph && mGraphHammer == Hammer) return;
		mGraphHammer = Hammer;
		mWalkPlayer = nullptr;
		mClipPlayer = nullptr;
		const auto Weapon = Hammer ? "Hammer.masset" : "LongSword.masset";
		for (const auto* Prefix : {"AG_Player_", "AG_"}) {
			mGraph = std::make_shared<UAnimGraphInstance>();
			mGraph->SetAnimGraph(AssetFolder() + Prefix + Weapon);
			mGraph->InitializeAnimation(mCharacter->GetMesh());
			auto* Root = mGraph->GetRootNode();
			auto* Locomotion = StateNode(Root, "Locomotion");
			mWalkPlayer = dynamic_cast<FAnimNode_BlendSpacePlayer*>(
				StateNode(Locomotion ? Locomotion : Root, "Walk"));
			if (mWalkPlayer && mWalkPlayer->mBlendSpace) return;
			MACAW_LOG(LogHunterPose, Warning, "Missing Hunter graph or samples: {}", mGraph->GetAnimGraph());
		}
	}

	void FHunterPose::SelectClipState() {
		auto* Root = mGraph->GetRootNode();
		const char* State = mMotion == -134 ? "Death" : mMotion == GrabbedMotion ? "Grabbed" :
			mMotion == -1 ? "Hit" : mMotion >= 10 && mMotion <= 13 ? "Evade" :
			mHammer && mMotion >= 116 && mMotion <= 120 ? "Charge" :
			mMotion == 1 || mMotion == 4 ? "Rest" : "Action";
		mClipPlayer = dynamic_cast<FAnimNode_SequencePlayer*>(StateNode(Root, State));
		if (!mClipPlayer) return; // Older packs use the native sequence node.
		// Re-enter from the hub even on same-state combos or interruptions.
		// Only the output node blends, so a pending transition never delays a hit.
		Root->Initialize(*mGraph);
		mGraph->SetBoolVariable(State, true);
		Root->Update(FAnimationUpdateContext{*mGraph, 0.f});
		mGraph->SetBoolVariable(State, false);
	}

	bool FHunterPose::Walk(bool Hammer, FVector Velocity, float Dt, bool Enter) {
		if (mGroundDeath || !mCharacter || !mWeapon || !mSaya) return false;
		Enter = Enter || !mGraph || mGraphHammer != Hammer || mClipPlayer;
		LoadGraph(Hammer);
		if (!mWalkPlayer || !mWalkPlayer->mBlendSpace) return false;
		auto* Root = mGraph->GetRootNode();
		if (Enter) {
			if (!BeginClip(1, Hammer, false, true)) return false;
			Root->Initialize(*mGraph);
			mMoving = false;
		}
		Velocity.z = 0;
		const auto Local = mCharacter->GetActorTransform().mRotation.Inverse().RotateVector(Velocity);
		const float Speed = Velocity.Length();
		mMoving = Speed > (mMoving ? .08f : .15f);
		mGraph->SetBoolVariable("Moving", mMoving);
		mGraph->SetBoolVariable("Stopped", !mMoving);
		// Keep the outgoing stride during the stop transition.
		if (mMoving) {
			constexpr float StrideSpeed = 4.31f;
			const float Weight = std::min(1.f, Speed / StrideSpeed);
			// Idle has bilinear weight (1-|x|)(1-|y|). Solve along
			// the velocity ray so diagonal and axial strides match.
			const float Sum = std::abs(Local.x) + std::abs(Local.y);
			const float Disc = Sum * Sum - 4.f * Weight * std::abs(Local.x * Local.y);
			const float Scale = 2.f * StrideSpeed * Weight /
				std::max(.001f, Sum + std::sqrt(std::max(0.f, Disc)));
			mGraph->SetFloatVariable("Forward", Local.x * Scale);
			mGraph->SetFloatVariable("Right", Local.y * Scale);
			mWalkPlayer->mPlayRate = std::max(1.f, Speed / StrideSpeed);
		}
		// Pose only. The stance owns movement and the active ability owns hit windows.
		const auto Revision = mGraph->GetCompiledGraphRevision();
		if (Enter && mMoving) {
			// Resolve the graph's Idle entry transition offscreen. The outer
			// blend goes straight from the last action pose to a live stride.
			mGraph->UpdateAnimation(0.f);
			mGraph->UpdateAnimation(.10f);
		}
		mGraph->UpdateAnimation(Dt);
		if (Revision != mGraph->GetCompiledGraphRevision() ||
			mGraph->GetPose().size() != mPose.size()) {
			mWalkPlayer = nullptr;
			mGraph.reset();
			return false;
		}
		ApplySample(std::min(mTime + Dt, Length()), false, true);
		return true;
	}

	bool FHunterPose::BeginClip(int Motion, bool Hammer, bool SampleStart, bool Locomotion) {
		if (mGroundDeath) return false;
		if (!mCharacter || !mWeapon || !mSaya) return false;
		const auto Dir = AssetFolder();
		const auto ID = Motion == -134 ? "plc_Damage_001_134" : Motion == -1 ? "fbc_Damage_001_001" :
			std::format("plw_{}_100_{:03}", Hammer ? "Hammer" : "LongSword", Motion);
		const Core::FString Path = Motion == GrabbedMotion ? "LocalHunter/Hunter_Grabbed_FaceDown.masset" : Dir+ID+".masset";
		Core::FString Error;
		Asset::UAnimSequence* Sequence = mCharacter->GetWorld()->GetAssets()->LoadAnimSequence(Path, Error);
		if (!Sequence || !Sequence->IsValid() || Sequence->IsRootLockForced()) {
			MACAW_LOG(LogHunterPose, Warning, "Cannot sample {}: {}", Path, Error);
			return false;
		}
		if (Hammer != mHammer) {
			if (!mWeapon->SetMeshPath(Dir+(Hammer ? "Ham054.masset" : "LS_Swd015.masset"))) return false;
			mSaya->SetHiddenInGame(Hammer);
		}
		const bool Blend = !mPreview && mSequence && !mPose.empty();
		mBlendFrames = Motion == -1 ? 3.f : Motion == GrabbedMotion ? 4.f :
			Motion == -134 ? 6.f : mMotion == -134 || (Hammer && (Motion == 1 || Motion == 4)) ? 12.f : 8.f;
		mCaptureOffsets = Blend && !Hammer && !mHammer && mMotion != -134;
		mSwordOffset = {};
		mSayaOffset = {};
		if (Blend) mBlendFrom = mPose;
		else mBlendFrom.clear();
		mMotion = Motion;
		if (mHammerBox) {
			if (Hammer && mWeapon->GetStaticMesh()) {
				auto* Pawn=CoreUObject::Cast<ATestCharacter>(mCharacter);
				const auto& Bounds=mWeapon->GetStaticMesh()->GetBounds();
				auto Center=(Bounds.mMinimum+Bounds.mMaximum)*.5f;
				Center.y=Bounds.mMaximum.y-.36f;
				auto T=mWeapon->GetTransform();
				T.mLocation=T.TransformPosition(Center+Pawn->HammerOffset);
				const auto R=Pawn->HammerPitchYawRoll;
				T.mRotation*=FQuat{FRotator{R.x,R.y,R.z}};
				mHammerBox->SetBoxExtent(Pawn->HammerHalfExtent);
				mHammerBox->SetTransform(T);
			}
		}
		if (Motion==128) mKickTarget={};
		mSequence = Sequence;
		mHammer = Hammer;
		auto* Mesh = mCharacter->GetMesh();
		mPreviousFacing = Mesh->GetTransform().mRotation;
		LoadGraph(Hammer);
		mClipPlayer = nullptr;
		if (!Locomotion) SelectClipState();
		mGraph->GetReferencePose(mPose);
		if (!Hammer && GripFrame(Motion)) {
			FAnimNode_SequencePlayer Grip;
			FPoseContext Reference{*mGraph};
			SeekPose(Grip, Sequence, GripFrame(Motion) / 60., Grip, Reference);
			mPose = std::move(Reference.mPose);
			auto Left = BonePose(mLeft), Spine = BonePose(mSpine);
			Spine.mScale = Left.mScale = {1.f, 1.f, 1.f};
			mGripAtTransfer = Left.GetRelativeTransform(Spine);
		}
		mTime = 0;
		if (SampleStart) Sample(0, false);
		return true;
	}

	float FHunterPose::Length() const { return mSequence ? float(mSequence->GetPlayLength()) : 0.f; }
	const Asset::UAnimSequence* FHunterPose::Sequence() const { return mSequence.Get(); }

	FTransform FHunterPose::BonePose(Index_t Bone) const {
		const auto& Bones = mCharacter->GetMesh()->GetSkeleton()->GetBones();
		FTransform Result = mPose[Bone];
		for (int P = Bones[Bone].GetParentIndex(); P >= 0; P = Bones[P].GetParentIndex())
			Result *= mPose[P];
		return Result;
	}

	void FHunterPose::BeginKickLift() {
		if (mMotion!=128 || mWireAirborne || !mSequence) return;
		mLaunchZ=mCharacter->GetActorLocation().z;
		mLaunchFloorZ=mLaunchZ-mCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
		mRootAtHit=mKickRoot;
		mWireAirborne=true;
		auto* Movement=mCharacter->GetCharacterMovement();
		Movement->StopMovementImmediately();
		Movement->SetMovementMode(EMovementMode::None);
	}

	void FHunterPose::RememberKickTarget(AActor* Target) {
		if (!mKickTarget && Target) mKickTarget=CoreUObject::MakeObjectRef(Target);
	}

	void FHunterPose::AimPlunge() {
		auto* Target=mKickTarget.Get();
		if (!Target || !mBladeBox || Target->GetWorld()!=mCharacter->GetWorld()) return;
		auto T=mCharacter->GetActorTransform();
		auto Aim=Target->GetActorLocation()-T.mLocation;
		Aim.z=0;
		const float Distance=Aim.Length();
		if (Distance<.001f) Aim=T.mRotation.ForwardVector();
		else Aim=Aim*(1.f/Distance);
		const float Back=std::clamp(1.25f-Distance,0.f,.35f);
		mCharacter->GetCharacterMovement()->MoveUpdatedComponent(Aim*(-Back),T.mRotation,true);
		T=mCharacter->GetActorTransform();
		// Predict blade position near ground level without moving or firing notifies.
		const float At=mTime;
		const auto XY=mLastXY;
		Sample(LandingTime(),false);
		auto Blade=mBladeBox->GetTransform().mLocation-T.mLocation
			+mCharacter->GetMesh()->GetTransform().TransformVector(mLastXY-XY);
		if (Blade.x*Blade.x+Blade.y*Blade.y<.0001f) Blade=T.mRotation.ForwardVector();
		const float Turn=(std::atan2(Aim.y,Aim.x)-std::atan2(Blade.y,Blade.x))*57.2957795f;
		T.mRotation=FQuat{FRotator{0,Turn,0}}*T.mRotation;
		mCharacter->SetActorTransform(T);
		Sample(At,false);
	}

	void FHunterPose::EndKickLift() {
		mKickTarget={};
		if (!mWireAirborne) return;
		mWireAirborne=false;
		auto* Movement=mCharacter->GetCharacterMovement();
		if (Movement->GetMovementMode()==EMovementMode::None)
			Movement->SetMovementMode(EMovementMode::Falling);
	}

	void FHunterPose::MoveWireVertical(float Time) {
		if (!mWireAirborne) return;
		auto* Movement=mCharacter->GetCharacterMovement();
		if (Movement->GetMovementMode()!=EMovementMode::None) { EndKickLift(); return; }
		auto T=mCharacter->GetActorTransform();
		float Z=T.mLocation.z;
		if (mMotion==128) {
			// Consume the remaining authored curve even on a late hit.
			const auto& Root=mSequence->GetDataModel().GetBoneAnimationTracks().front().mInternalTrack.mPosKeys;
			const float Peak=Root.back().z;
			const float Alpha=std::clamp((mKickRoot-mRootAtHit)/std::max(.0001f,Peak-mRootAtHit),0.f,1.f);
			Z=mLaunchZ+Peak*Alpha;
		} else if (mMotion==138) {
			const float Alpha=std::clamp(Time/std::max(.001f,LandingTime()),0.f,1.f);
			if (Alpha<=0.f) return;
			auto* Capsule=mCharacter->GetCapsuleComponent();
			const float Half=Capsule->GetScaledCapsuleHalfHeight().GetBase();
			const float ReleaseZ=mLaunchFloorZ+Half+.10f;
			T.mLocation.z=std::lerp(mApexZ,ReleaseZ,Alpha*Alpha);
			// Avoid releasing inside the victim: normal floor recovery can push
			// the player back onto its head. Keep world geometry blocking sideways.
			auto* Victim=CoreUObject::Cast<ACharacter>(mKickTarget.Get());
			if (Victim && Victim->GetWorld()==mCharacter->GetWorld()) {
				auto* Body=Victim->GetCapsuleComponent();
				const auto Center=Body->GetTransform().mLocation;
				const float Radius=Capsule->GetScaledCapsuleRadius().GetBase();
				auto Away=T.mLocation-Center;
				Away.z=0;
				const float Dist=Away.Length();
				float Push=Radius+Body->GetScaledCapsuleRadius().GetBase()+.05f-Dist;
				if (Push>0 && std::abs(ReleaseZ-Center.z)<Half+Body->GetScaledCapsuleHalfHeight().GetBase()) {
					Away=Dist>.001f ? Away*(1.f/Dist) : T.mRotation.ForwardVector()*-1.f;
					if (auto* Scene=mCharacter->GetWorld()->GetPhysicsScene()) {
						for (float Dz : {Radius-Half,0.f,Half-Radius}) {
							auto P=T.mLocation;
							P.z+=Dz;
							PhysicsRuntime::FBodySweepHit Wall{};
							if (Scene->SweepSphere(P,Away*Push,Core::FLength::FromBase(Radius),Wall,
								[&](const PhysicsRuntime::FBodyInstance& B) {
									auto* C=B.GetOwnerComponent();
									return C && (C->GetOwner()==mCharacter || C->GetOwner()==Victim);
								})) Push=std::clamp(Wall.mDistance.GetBase()-.01f,0.f,Push);
						}
					}
					T.mLocation+=Away*Push;
				}
			}
			mCharacter->SetActorTransform(T);
			if (Alpha>=1.f) {
				Movement->StopMovementImmediately();
				EndKickLift();
			}
			return;
		} else { EndKickLift(); return; }
		FHitResult Hit;
		Movement->SafeMoveUpdatedComponent({0,0,Z-T.mLocation.z},T.mRotation,true,Hit);
		if (mMotion==128) mApexZ=mCharacter->GetActorLocation().z;
	}

	void FHunterPose::Sample(float Time, bool Move) {
		if (!mSequence || !mWeapon || !mSaya) return;
		// The stance clock resumes on landing after the airborne release.
		if (mMotion == -1 && !mPreview) Time = std::max(Time, mTime);
		Time = std::clamp(Time, 0.f, Length());
		ApplySample(Time, Move);
	}

	// Native output stage shared by every state. Strip/consume movement on
	// the incoming sample before blending. Publish only this node's result.
	struct FHunterPose::FOutputNode final : FAnimNode_Base {
		FHunterPose& Hunter;
		float Time;
		bool Move, Locomotion;
		FOutputNode(FHunterPose& H, float T, bool M, bool L) : Hunter(H), Time(T), Move(M), Locomotion(L) {}
		const Core::FString& GetNodeType() const override {
			static const Core::FString Type{"Hunter Output"};
			return Type;
		}
		void Evaluate(FPoseContext& Out) override {
			auto& H = Hunter;
			if (Locomotion) H.mPose = H.mGraph->GetPose();
			else {
				const double At = H.mMotion == -134 ? H.mDeathFrame / 60. : Time;
				if (H.mClipPlayer) SeekPose(*H.mClipPlayer, H.Sequence(), At, *H.mGraph->GetRootNode(), Out);
				else {
					FAnimNode_SequencePlayer Legacy;
					SeekPose(Legacy, H.Sequence(), At, Legacy, Out);
				}
				H.mPose = std::move(Out.mPose);
			}
			H.CorrectAndBlend(Time, Move);
			Out.mPose = std::move(H.mPose);
		}
	};

	void FHunterPose::CorrectAndBlend(float Time, bool Move) {
		auto* Mesh = mCharacter->GetMesh();
		const bool Death = mMotion == -134;
		if (!mHammer && mMotion==128) {
			mKickRoot=mPose[0].mLocation.z;
			mPose[0].mLocation.z=0; // the capsule consumes this channel only after damage
		}
		// Accept both original Cog motion and a cache with XY already moved to RiseRoot.
		FVector XY = mCog == 0 ? mPose[0].mLocation : mPose[0].TransformPosition(mPose[mCog].mLocation);
		XY.z = 0;
		if (!Death && Move && Time > mTime) {
			auto* Movement = mCharacter->GetCharacterMovement();
			auto Delta = Mesh->GetTransform().TransformVector(XY - mLastXY);
			FHitResult Hit;
			if (mWireAirborne && mMotion==138)
				Movement->MoveUpdatedComponent(Delta,mCharacter->GetActorTransform().mRotation,true,&Hit);
			else
				Movement->SafeMoveUpdatedComponent(Delta,mCharacter->GetActorTransform().mRotation,true,Hit);
			MoveWireVertical(Time);
			if (mPreview) {
				mRequested += Delta;
				if (Hit.mBlockingHit) mBlocked += Delta.Length() * (1.f - Hit.mTime);
			}
		}
		const float Frame = Time * 60.f;
		if (Time < mTime || Frame >= mBlendFrames) mBlendFrom.clear();
		mTime = Time;
		mLastXY = XY;
		if (Death) {
			const int I = int(mDeathFrame);
			// Fresh local root each sample: preserve horizontal travel and lift
			// the entire skeleton without moving the capsule or attached copies.
			mPose[0].mLocation.z += std::lerp(mDeathLift[I],mDeathLift[std::min(214,I+1)],float(mDeathFrame-I));
		} else mPose[0].mLocation -= XY;
		// The partially inserted sword and saya must stay aligned in both
		// hands. Tilt their common spine ancestor while leaving legs and Cog alone.
		if (mMotion == 151 && Frame >= 18.f) {
			auto Hand = BonePose(mLeft);
			Hand.mScale = {1.f, 1.f, 1.f};
			const auto Spine = BonePose(mSpine);
			const auto Lift = Tilt(Hand.TransformPosition(SayaTip) - Spine.mLocation, .13f - Spine.mLocation.z);
			mPose[mSpine].mRotation *= Spine.mRotation.Inverse() * Lift * Spine.mRotation;
		}
		// Blend only the stripped poses. Collision always sees the new clip's
		// unblended trajectory; interruption never replays a previous root offset.
		if (!mBlendFrom.empty()) {
			const float Alpha = Ramp(Frame, 0, mBlendFrames);
			// Aim may turn the capsule immediately after Play. Keep the previous
			// visual facing at f0, then reach the requested facing before contact.
			auto Root = mBlendFrom.front();
			const auto Turn = Mesh->GetTransform().mRotation.Inverse() * mPreviousFacing;
			Root.mRotation = Turn * Root.mRotation;
			Root.mLocation = Turn.RotateVector(Root.mLocation);
			FSampledPose From(mBlendFrom), To(mPose);
			FAnimNode_TwoWayBlend Blend;
			Blend.mA.mLinkedNode = &From;
			Blend.mB.mLinkedNode = &To;
			Blend.mAlpha = Alpha;
			auto& Instance = *mGraph;
			Blend.Update(FAnimationUpdateContext{Instance, 0.f});
			FPoseContext Result{Instance};
			std::swap(Root, mBlendFrom.front());
			Blend.Evaluate(Result);
			std::swap(Root, mBlendFrom.front());
			mPose = std::move(Result.mPose);
		}
	}

	void FHunterPose::ApplySample(float Time, bool Move, bool Locomotion) {
		auto* Mesh = mCharacter->GetMesh();
		FOutputNode Output{*this, Time, Move, Locomotion};
		FPoseContext Result{*mGraph};
		Output.Evaluate(Result);
		mPose = std::move(Result.mPose);
		Core::TArray<FMatrix> Matrices;
		Matrices.reserve(mPose.size());
		for (const auto& Bone : mPose) Matrices.push_back(Bone.ToMatrix());
		Mesh->SetAnimatedLocalPose(std::move(Matrices));
		if (mMotion != -134) Attach(Time * 60.f);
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

		const auto Spine = Back;
		const float Floor = Mesh->GetTransform().mLocation.z;
		// Relative socket measured at LS003 frame 65. Add 9cm for shoulder armor.
		Back.mLocation = Back.TransformPosition({-.46978f, -.33025f, .51016f});
		Back.mRotation *= FQuat{-.664765f, -.272493f, -.221795f, .659273f}.Normalized();
		float Right = 0, HandSaya = 0;
		const float Contact = float(GripFrame(mMotion));
		switch (mMotion) {
		case 151: Right = 1; HandSaya = Ramp(Frame, 5, Contact); break;
		case 152: Right = HandSaya = 1; break;
		case 153: HandSaya = 1 - Ramp(Frame, 29, 36); break;
		case 154: Right = 1 - Ramp(Frame, 37, 44); HandSaya = 1 - Ramp(Frame, Contact, 24); break;
		case 155: Right = 1 - Ramp(Frame, 46, 54); HandSaya = 1 - Ramp(Frame, Contact, 31); break;
		}
		auto Saya = HandSaya >= 1 ? L : Back;
		if (HandSaya > 0 && HandSaya < 1) {
			const auto Held = Contact ? mGripAtTransfer * Spine : L;
			Saya = Back.Blend(Held, HandSaya);
			// Arc around the shoulder instead of pulling the grip through the torso.
			auto P = Back.TransformPosition(Grip) * (1.f-HandSaya) + Held.TransformPosition(Grip) * HandSaya;
			if (Contact) {
				const FVector Arc = mMotion == 155 ? FVector{.24f, -.20f, 0.f} : FVector{.36f, -.32f, 0.f};
				P += Spine.TransformVector(Arc) * (4.f * HandSaya * (1.f-HandSaya));
			}
			Saya.mLocation += P - Saya.TransformPosition(Grip);
		}
		LiftProp(Saya, Strap * (1.f-HandSaya) + Grip * HandSaya, SayaTip, Floor + .13f * Saya.mScale.z);
		auto Sword = L.Blend(R, Right);
		if (mMotion == 151) LiftProp(Sword, {0.f,.02f,0.f}, SwordTip, Floor + .06f * Sword.mScale.z);
		if (mMotion == 153 || mMotion == -1) Sword = Saya;
		if (mMotion == 109) Sword = Sword.Blend(Saya, Ramp(Frame, 109, 121));
		if (!mBlendFrom.empty()) {
			// Preserve prop world transforms on the first frame, even when the
			// previous clip was cancelled halfway through its own transfer.
			if (mCaptureOffsets) {
				mSwordOffset = mWeapon->GetTransform().GetRelativeTransform(Sword);
				mSayaOffset = mSaya->GetTransform().GetRelativeTransform(Saya);
			}
			const float Alpha = Ramp(Frame, 0, mBlendFrames);
			Sword = mSwordOffset.Blend({}, Alpha) * Sword;
			Saya = mSayaOffset.Blend({}, Alpha) * Saya;
			if (mCaptureOffsets && Setting("MACAW_HUNTER_TRACE") == "1") {
				MACAW_LOG(LogHunterPose, Log, "enter {} tip jumps sword={:.6f} saya={:.6f} m",
					mMotion, (Sword.TransformPosition(SwordTip) - mWeapon->GetTransform().TransformPosition(SwordTip)).Length(),
					(Saya.TransformPosition(SayaTip) - mSaya->GetTransform().TransformPosition(SayaTip)).Length());
			}
			mCaptureOffsets = false;
		}
		mWeapon->SetTransform(Sword);
		mSaya->SetTransform(Saya);
	}

	UBoxComponent* FHunterPose::HammerBox() const { return mHammerBox.Get(); }
	UBoxComponent* FHunterPose::KickBox() const { return mKickBox.Get(); }
	UBoxComponent* FHunterPose::BladeBox() const { return mBladeBox.Get(); }

	bool FHunterPose::GetHammerHeadWorldLocation(FVector& Location) const {
		const auto* Mesh = mHammer && mWeapon ? mWeapon->GetStaticMesh() : nullptr;
		if (!Mesh) {
			return false;
		}

		// Ham054의 몸체 중심은 손잡이 축(+Y) 끝에서 54cm 안쪽. 타격 박스의 보정값과 독립된 연출 원점
		const auto& Bounds = Mesh->GetBounds();
		FVector Center = (Bounds.mMinimum + Bounds.mMaximum) * .5f;
		Center.y = Bounds.mMaximum.y - .54f;
		Location = mWeapon->GetTransform().TransformPosition(Center);
		return true;
	}

	void FHunterPose::Blade(FVector& Base, FVector& Tip) const {
		if (!mWeapon) { Base = Tip = {}; return; }
		const auto& T = mWeapon->GetTransform();
		if (mHammer && mWeapon->GetStaticMesh()) {
            const auto& Bounds=mWeapon->GetStaticMesh()->GetBounds();
            auto Center=(Bounds.mMinimum+Bounds.mMaximum)*.5f;
            Center.y=Bounds.mMaximum.y-.36f;
            Base=T.TransformPosition(Center-FVector{.44f,0,0});
            Tip=T.TransformPosition(Center+FVector{.44f,0,0});
            return;
        }
		Base = T.TransformPosition({0.f, .21f, 0.f});
		Tip = T.TransformPosition(SwordTip);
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
