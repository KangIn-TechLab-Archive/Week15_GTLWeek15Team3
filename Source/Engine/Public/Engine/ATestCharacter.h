#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/ACharacter.h"
#include "Engine/HunterPose.h"
#include "Engine/AbilitySystem/GA_HunterStance.h"
#include "ATestCharacter.generated.h"

namespace Engine {

	// 스켈레탈 메시, 애님 그래프, 스프링 암 카메라가 기본 연결된 테스트 플레이어 캐릭터
	UCLASS()
	class ATestCharacter final : public Engine::ACharacter {
		GENERATED_BODY()

	public:
		UPROPERTY(Edit, Serialize, Category = "GAS")
		bool mEnableGASPlayerLab{false};
		UPROPERTY(Edit, Serialize, Category = "Hunter Blade")
		FVector BladeCenter{.1855f,1.336f,0.f};
		UPROPERTY(Edit, Serialize, Category = "Hunter Blade")
		FVector BladeHalfExtent{.065f,1.206f,.065f};
		UPROPERTY(Edit, Serialize, Category = "Hunter Blade")
		FVector BladePitchYawRoll{0.f,-9.355f,0.f};
		UPROPERTY(Edit, Serialize, Category = "Hunter Hammer")
		FVector HammerOffset{0,0,0};
		UPROPERTY(Edit, Serialize, Category = "Hunter Hammer")
		FVector HammerHalfExtent{.505f,.065f,.065f};
		UPROPERTY(Edit, Serialize, Category = "Hunter Hammer")
		FVector HammerPitchYawRoll{0,0,0};
		UPROPERTY(Edit, Serialize, Category = "Hunter Hammer")
		FVector HammerTint{1,.83f,.50f};
		UPROPERTY(Edit, Serialize, Category = "Hunter Hammer")
		FVector HammerSpinTint{1,.63f,.23f};
		UPROPERTY(Edit, Serialize, Category = "Hunter Hammer")
		float HammerTrailWidthScale{1.f};
		UPROPERTY(Edit, Serialize, Category = "Hunter Hammer")
		float HammerImpactScale{1.f};
		FHunterPose Hunter;
		FHunterInput HunterInput;
		GA_HunterStance* Stance() const;
		bool BeginGrabbed();
		void EndGrabbed(const FVector& ReleaseVelocity);
		bool IsGrabbed() const { return mGrabbed; }
		bool IsLockedOn() const { return mLockOnTarget.IsValid(); }
		void UpdateLockOn(unsigned PadButtons, bool KeyPressed, float DeltaTime);
	private:
		// 보스전 패드 R3 락온 대상과 R3 눌림 판정용 직전 패드 버튼
		CoreUObject::TObjectRef<AActor> mLockOnTarget;
		unsigned mPreviousPadButtons{};
		bool mGrabbed = false;
		bool mRecoveringFromGrab = false;
		bool mGrabRootMotion = false;
		PhysicsRuntime::ECollisionEnabled mGrabCapsuleCollision = PhysicsRuntime::ECollisionEnabled::QueryAndPhysics;
		void BindHunter();
		void UnbindHunter();
		CoreUObject::TObjectRef<UAbilitySystemComponent> mHunterASC;
		FGameplayAbilitySpecHandle mStance;
	public:

		// Field의 BlockoutPlayer에만 저장하는 임시 잽 선택값. 같은 클래스를 쓰는 보스방과 이 속성이 없는 기존 맵은 기본값 false로 데모 근접 공격 선택
		UPROPERTY(Edit, Serialize, Category = "GAS")
		bool mEnableFieldJab{false};

		ATestCharacter();
		~ATestCharacter() override;

	public:
		bool InitializeDefaultComponents() override;
		void BeginPlay() override;
		void OnPlayerStateReady() override;
		void OnPlayerStateDetached() override;
		bool UsesPlayerState() const override;
		void Tick(float DeltaTime) override;
		void Input(const Core::FInput& Input, float DeltaTime) override;
		void EndPlay() override;

		const Core::FString& GetDefaultMeshPath() const;
		bool SetDefaultMeshPath(const Core::FString& Path);

		const Core::FString& GetDefaultSkeletonPath() const;
		bool SetDefaultSkeletonPath(const Core::FString& Path);

		const Core::FString& GetDefaultAnimGraphPath() const;
		bool SetDefaultAnimGraphPath(const Core::FString& Path);

		float GetJogSpeed() const;
		bool SetJogSpeed(float Speed);

		float GetSprintSpeed() const;
		bool SetSprintSpeed(float Speed);

		float GetCrouchSpeed() const;
		bool SetCrouchSpeed(float Speed);

		float GetCameraDistance() const;
		bool SetCameraDistance(float Distance);

		float GetCameraTargetHeight() const;
		bool SetCameraTargetHeight(float Height);

		float GetLookSensitivity() const;
		bool SetLookSensitivity(float Sensitivity);

		bool ShouldAutoActivateCamera() const;
		bool SetAutoActivateCamera(bool AutoActivate);

	private:
		void ApplyDefaultCharacterAssets();
		void UpdateAnimationParameters();

	private:
		UPROPERTY(Edit, Serialize, Category = "Character Assets", Meta = (AssetType = "SkeletalMesh"), Getter = GetDefaultMeshPath, Setter = SetDefaultMeshPath)
		Core::FString mDefaultMeshPath{"Characters/UAL1_Standard/UAL1_Standard.masset"};

		UPROPERTY(Edit, Serialize, Category = "Character Assets", Meta = (AssetType = "Skeleton"), Getter = GetDefaultSkeletonPath, Setter = SetDefaultSkeletonPath)
		Core::FString mDefaultSkeletonPath{"Characters/UAL1_Standard/UAL1_Standard_Skeleton.masset"};

		UPROPERTY(Edit, Serialize, Category = "Character Assets", Meta = (AssetType = "AnimGraph"), Getter = GetDefaultAnimGraphPath, Setter = SetDefaultAnimGraphPath)
		Core::FString mDefaultAnimGraphPath{"Animation/AG_ThirdPerson.masset"};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetJogSpeed, Setter = SetJogSpeed)
		float mJogSpeed{3.5f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetSprintSpeed, Setter = SetSprintSpeed)
		float mSprintSpeed{6.0f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetCrouchSpeed, Setter = SetCrouchSpeed)
		float mCrouchSpeed{1.5f};

		UPROPERTY(Edit, Serialize, Category = "Camera", Getter = GetCameraDistance, Setter = SetCameraDistance)
		float mCameraDistance{4.0f};

		UPROPERTY(Edit, Serialize, Category = "Camera", Getter = GetCameraTargetHeight, Setter = SetCameraTargetHeight)
		float mCameraTargetHeight{0.5f};

		UPROPERTY(Edit, Serialize, Category = "Camera", Getter = GetLookSensitivity, Setter = SetLookSensitivity)
		float mLookSensitivity{0.18f};

		UPROPERTY(Edit, Serialize, Category = "Camera", Getter = ShouldAutoActivateCamera, Setter = SetAutoActivateCamera)
		bool mAutoActivateCamera{true};

		bool mCrouching{};
		bool mDancing{};
	};

}
