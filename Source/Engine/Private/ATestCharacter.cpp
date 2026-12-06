#include "Engine/ATestCharacter.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/AProjectGameModeBase.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/ULevel.h"
#include "Engine/AHUD.h"
#include "Asset/FAssetManager.h"
#include "Core/Input.h"
#include "Core/Log/Log.h"
#include "Core/Math/FQuat.h"
#include "Core/Math/FRotator.h"
#include "Core/Math/FTransform.h"
#include "Core/Math/FVector2.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/APlayerController.h"
#include "Engine/AbilitySystem/Examples/DemoPlayerLab.h"
#include "Engine/AbilitySystem/Examples/GA_Demo_Death.h"
#include "Engine/AbilitySystem/Examples/GA_Demo_MeleeSlash.h"
#include "Engine/AbilitySystem/Examples/GA_FieldJab.h"
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/Animation/UAnimGraphInstance.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/USpringArmComponent.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Engine {

	namespace {
		DEFINE_LOG_CATEGORY_STATIC(LogCharacterAbilities, Log, All);
		constexpr float DegreesToRadians = 3.14159265358979323846f / 180.0f;
	}

	ATestCharacter::ATestCharacter() = default;

	ATestCharacter::~ATestCharacter() = default;

	bool ATestCharacter::InitializeDefaultComponents() {
		if (!Engine::ACharacter::InitializeDefaultComponents()) {
			return false;
		}

		if (Engine::USkeletalMeshComponent* Mesh{GetMesh()}) {
			// 캐릭터 메시의 정면이 캡슐의 전방 축과 일치하도록 회전 보정
			Mesh->SetTransform(FTransform{FVector{0.0f, 0.0f, -0.90f}, FQuat{FRotator{0.0f, 90.0f, 0.0f}}, FVector{1.0f, 1.0f, 1.0f}});
		}

		if (Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()}) {
			Movement->SetMaxWalkSpeed(mJogSpeed);
			Movement->SetMaxAcceleration(24.0f);
			Movement->SetBrakingDecelerationWalking(24.0f);
			Movement->SetJumpZVelocity(6.0f);
			Movement->SetGravityScale(1.5f);
			Movement->SetOrientRotationToMovement(true);
			Movement->SetRotationRateYaw(540.0f);
		}

		if (Engine::USpringArmComponent* Boom{GetCameraBoom()}) {
			Boom->SetTargetArmLength(mCameraDistance);
			Boom->SetTargetOffset({0.0f, 0.0f, mCameraTargetHeight});
		}

		ApplyDefaultCharacterAssets();

		return true;
	}

	void ATestCharacter::BeginPlay() {
		Engine::ACharacter::BeginPlay();

		mCrouching = false;
		mDancing = false;

		ApplyDefaultCharacterAssets();

		if (Engine::USpringArmComponent* Boom{GetCameraBoom()}) {
			Boom->SetTargetArmLength(mCameraDistance);
			Boom->SetTargetOffset({0.0f, 0.0f, mCameraTargetHeight});
			Boom->SetControlRotation(FRotator{-12.0f, FRotator{GetActorTransform().mRotation}.yaw, 0.0f});
			Boom->UpdateDesiredArmLocation(0.0f);
		}

		if (Engine::UWorld* World{GetWorld()}) {
			// 플레이어 컨트롤러가 있으면 실제로 빙의된 폰만 입력과 카메라를 소유
			const Engine::APlayerController* Controller{World->GetFirstPlayerController()};
			bool ShouldActivateCamera{};

			if (Controller != nullptr) {
				ShouldActivateCamera = (Controller->GetPawn() == this);
			} else {
				if (World->GetInputTarget() == nullptr) {
					World->SetInputTarget(this);
				}

				ShouldActivateCamera = (World->GetInputTarget() == this);
			}

			if (mAutoActivateCamera && ShouldActivateCamera) {
				if (Engine::UCameraComponent* Camera{GetFollowCamera()}) {
					World->SetActiveCamera(Camera);

					if (Engine::APlayerCameraManager* CameraManager{World->GetPlayerCameraManager()}) {
						CameraManager->SetViewTarget(this);
					}
				}
			}
		}

		if (GetPlayerState() || mEnableGASPlayerLab) {
			OnPlayerStateReady();
			UpdateAnimationParameters();
			return;
		}

		auto* ASC = UAbilitySystemComponent::Find(this);
		if (!ASC && AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>())) {
			ASC = UAbilitySystemComponent::Find(this);
		}
		const bool Player = GetWorld() && GetWorld()->GetInputTarget() == this;
		if (Player && !mEnableFieldJab && !mEnableGASPlayerLab && !Hunter.BeginPreview(*this)) {
			BindHunter();
		}

		if (ASC && !(Stance() && Stance()->Ready()) && ASC->InitAttributeSet<UDemoAttributeSet>()) {
			ASC->GiveAbility(mEnableFieldJab
				? GA_FieldJab::StaticClass()
				: GA_Demo_MeleeSlash::StaticClass());
			ASC->GiveAbility(GA_Demo_Death::StaticClass());
		}
		UpdateAnimationParameters();
	}

	bool ATestCharacter::UsesPlayerState() const {
		// The standalone ThirdPerson template has no Hunter loadout, even with Lab keys disabled.
		const auto* Assets = GetWorld() ? GetWorld()->GetAssets() : nullptr;
		std::error_code Error;
		if (mEnableGASPlayerLab) return true;
		return Assets && std::filesystem::is_regular_file(
			Assets->GetContentRoot() / FHunterPose::AssetFolder() / "Hunter_Skeleton.masset", Error);
	}

	GA_HunterStance* ATestCharacter::Stance() const {
		auto* ASC = mHunterASC.Get();
		auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(mStance) : nullptr;
		return Spec ? static_cast<GA_HunterStance*>(Spec->Instance.get()) : nullptr;
	}

	void ATestCharacter::BindHunter() {
		auto* ASC = UAbilitySystemComponent::Find(this);
		if (!ASC || !ASC->IsPlaying()) return;
		mHunterASC = CoreUObject::MakeObjectRef(ASC);
		mStance = ASC->GiveAbility(GA_HunterStance::StaticClass());
		ASC->TryActivateAbility(mStance);
		if (!Stance() || !Stance()->Ready()) UnbindHunter();
	}

	void ATestCharacter::UnbindHunter() {
		if (auto* ASC = mHunterASC.Get()) {
			if (auto* Ability = Stance()) Ability->CancelAbility();
			ASC->ClearAbility(mStance);
		}
		mStance = {};
		mHunterASC = {};
		HunterInput = {};
	}

	void ATestCharacter::OnPlayerStateReady() {
		auto* ASC = UAbilitySystemComponent::Find(this);
		if (!GetPlayerState() || !ASC || !ASC->IsPlaying() || (Stance() && Stance()->Ready())) return;
		if (mEnableGASPlayerLab) {
			// PlayerState outlives possession. Install delegates and grants only once.
			if (!ASC->GetAttributeSet<UDemoAttributeSet>() && ASC->InitAttributeSet<UDemoAttributeSet>()) {
				ASC->GiveAbility(GA_Demo_MeleeSlash::StaticClass());
				ASC->GiveAbility(GA_Demo_Death::StaticClass());
				SetupDemoPlayerLab(*ASC);
			}
			return;
		}
		if (!Hunter.BeginPreview(*this)) BindHunter();
	}

	namespace {
		bool LockOnCandidate(Engine::AActor& Actor) {
			if (!Actor.IsVisible() || Actor.IsPendingDestroy()) return false;
			const auto* ASC = Engine::UAbilitySystemComponent::Find(&Actor);
			// 보스 태그를 붙이는 곳이 없어 적 캐릭터와 보스·몬스터 태그를 모두 후보로 사용
			if (!ASC || ASC->HasMatchingGameplayTag(Engine::TAG_Character_State_Dead) || ASC->HasMatchingGameplayTag(Engine::TAG_State_Dead)) return false;
			if (ASC->GetNumericAttribute(Engine::UCharacterBaseAttributeSet::GetHealthAttribute()) <= 0.f) return false;
			return CoreUObject::Cast<Engine::AEnemyCharacter>(&Actor) || ASC->HasMatchingGameplayTag(Engine::TAG_Character_Boss) ||
				ASC->HasMatchingGameplayTag(Engine::TAG_Character_Monster);
		}
	}

	void ATestCharacter::UpdateLockOn(unsigned PadButtons, bool KeyPressed, float DeltaTime) {
		using P = Core::FInput::FPad;
		const bool Pressed{KeyPressed || ((PadButtons & P::RS) != 0 && (mPreviousPadButtons & P::RS) == 0)};
		mPreviousPadButtons = PadButtons;
		auto* World{GetWorld()};
		// 보스방에서만 R3(키보드 0)로 가장 가까운 생존 보스를 락온하고, 다시 누르면 해제
		if (Pressed && mLockOnTarget.IsValid()) {
			mLockOnTarget = {};
		} else if (Pressed && World && CoreUObject::Cast<Engine::ABossArenaGameMode>(World->GetAuthGameMode())) {
			Engine::AActor* Best{};
			float BestDistance{};
			for (auto* Level : World->GetActiveLevels()) {
				if (!Level) continue;
				for (const auto& Actor : Level->GetActors()) {
					if (!Actor || Actor.get() == this || !LockOnCandidate(*Actor)) continue;
					// 보스(Malenia)를 먼저 고르고, 없으면 가장 가까운 적
					const float Distance{(Actor->GetActorLocation() - GetActorLocation()).LengthSquared() - (Actor->GetName() == "Malenia" ? 1.e6f : 0.f)};
					if (!Best || Distance < BestDistance) { Best = Actor.get(); BestDistance = Distance; }
				}
			}
			if (Best) mLockOnTarget = CoreUObject::MakeObjectRef(Best);
		}
		auto* Target{mLockOnTarget.Get()};
		if (Target && !LockOnCandidate(*Target)) { mLockOnTarget = {}; Target = nullptr; }
		const bool Hammer{Stance() && Stance()->HammerEquipped()};
		if (auto* Hud = GetWorld() ? GetWorld()->GetHUD() : nullptr) {
			// 캡슐 중심에서 반 높이의 35%만큼 올린 가슴 위치에 HUD 맨 위 흰 원 표시
			FVector Chest{Target ? Target->GetActorLocation() : FVector{}};
			if (auto* Body = Target ? CoreUObject::Cast<Engine::ACharacter>(Target) : nullptr) {
				const auto* Capsule = Body->GetCapsuleComponent();
				Chest = Capsule->GetTransform().mLocation + FVector{0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight().GetBase() * .35f};
			}
			Hud->SetLockOnMarker(Target && !Hammer, Chest);
		}
		auto* Boom{GetCameraBoom()};
		if (!Target || !Boom || Hammer) return;
		// 락온 중 좌우 시점 입력은 막고 카메라 yaw가 계속 보스를 향하게 함. 이동은 기존처럼 카메라 기준
		const FVector ToTarget{Target->GetActorLocation() - GetActorLocation()};
		if (ToTarget.x * ToTarget.x + ToTarget.y * ToTarget.y < 1.e-4f) return;
		FRotator Rotation{Boom->GetControlRotation()};
		const float Desired{std::atan2(ToTarget.y, ToTarget.x) * 57.2957795f};
		Rotation.yaw += std::remainder(Desired - Rotation.yaw, 360.f) * std::min(1.f, 15.f * DeltaTime);
		Boom->SetControlRotation(Rotation);
	}

	void ATestCharacter::OnPlayerStateDetached() {
		UnbindHunter();
	}

	void ATestCharacter::Tick(float DeltaTime) {
		Engine::ACharacter::Tick(DeltaTime);

		if (!HasBegunPlay()) {
			return;
		}

		if (Engine::USpringArmComponent* Boom{GetCameraBoom()}) {
			const float TargetZ{mCrouching ? (mCameraTargetHeight * 0.45f) : mCameraTargetHeight};
			Boom->SetTargetOffset({0.0f, 0.0f, TargetZ});
		}

		UpdateAnimationParameters();
		Hunter.TickPreview(DeltaTime);
		if (mRecoveringFromGrab && GetCharacterMovement()->IsMovingOnGround()) {
			mRecoveringFromGrab = false;
			const UAbilitySystemComponent* AbilitySystem = UAbilitySystemComponent::Find(this);
			if (AbilitySystem != nullptr && AbilitySystem->HasMatchingGameplayTag(TAG_State_Dead)) {
				Hunter.BeginGroundDeath();
			}
		}
		if (mGrabbed || mRecoveringFromGrab) {
			Hunter.TickGrabbedPose(DeltaTime);
		} else {
			if (GA_HunterStance* Ability = Stance()) Ability->Tick(DeltaTime);
		}
	}

	bool ATestCharacter::BeginGrabbed() {
		if (mGrabbed || mRecoveringFromGrab) {
			return false;
		}

		mGrabbed = true;
		if (GA_HunterStance* Ability = Stance()) {
			Ability->React();
		}
		StopJumping();
		ConsumeMovementInputVector();
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->SetMovementMode(EMovementMode::None);
		mGrabCapsuleCollision = GetCapsuleComponent()->GetCollisionEnabled();
		GetCapsuleComponent()->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
		mGrabRootMotion = GetMesh()->IsRootMotionAppliedToActor();
		GetMesh()->SetApplyRootMotionToActor(false);
		return true;
	}

	void ATestCharacter::EndGrabbed(const FVector& ReleaseVelocity) {
		if (!mGrabbed) {
			return;
		}
		mGrabbed = false;
		mRecoveringFromGrab = true;
		Hunter.EndGrabbedPose();
		GetCapsuleComponent()->SetCollisionEnabled(mGrabCapsuleCollision);
		GetMesh()->SetApplyRootMotionToActor(mGrabRootMotion);
		GetCharacterMovement()->SetMovementMode(EMovementMode::Falling);
		GetCharacterMovement()->SetVelocity(ReleaseVelocity);
	}

	void ATestCharacter::Input(const Core::FInput& Input, float DeltaTime) {
		Engine::APawn::Input(Input, DeltaTime);
		const bool NextPattern = Input.WasPressed(static_cast<Core::EKey>('1'), Core::EInputRoute::Game);
		const bool PlayPattern = Input.WasPressed(static_cast<Core::EKey>('2'), Core::EInputRoute::Game);
		if (NextPattern || PlayPattern) {
			if (AEnemyCharacter* Enemy = CoreUObject::Cast<AEnemyCharacter>(GetWorld()->FindActor("Malenia")); Enemy != nullptr && Enemy->IsPatternTestMode()) {
				if (NextPattern) {
					Enemy->SelectNextTestPattern();
				}
				if (PlayPattern) {
					Enemy->PlayTestPattern();
				}
			}
		}
		auto* Combat = Stance();
		auto* Stats = UAbilitySystemComponent::Find(this);
		const auto Pad = HunterInput.Sample(Input, Combat && Combat->Ready() &&
			Stats && !Stats->HasMatchingGameplayTag(TAG_State_Dead) && !mGrabbed && !mRecoveringFromGrab);
		if (HunterInput.FlaskPressed() || Input.WasPressed(Core::EKey::R, Core::EInputRoute::Game)) {
			if (auto* ASC = UAbilitySystemComponent::Find(this)) HunterEffects::TryUseHealingFlask(*ASC);
		}

		if (mGrabbed || mRecoveringFromGrab) {
			if (Engine::USpringArmComponent* Boom = GetCameraBoom()) {
				const FVector2 MouseDelta = Input.GetMouseDelta(Core::EInputRoute::Game);
				Boom->AddControlYawInput(MouseDelta.x * mLookSensitivity);
				Boom->AddControlPitchInput(-MouseDelta.y * mLookSensitivity);
			}
			return;
		}

		if (auto* ASC = UAbilitySystemComponent::Find(this); ASC && !(Stance() && Stance()->Ready())) {
			if (mEnableGASPlayerLab) InputDemoPlayerLab(*ASC, Input);
			if (Input.WasPressed(Core::EKey::F, Core::EInputRoute::Game)) {
				// 입력 시점에는 능력만 시작. 빗맞음과 명중은 손이 뻗는 타격 알림 시점에 판정하므로 아래 로그는 활성화 결과
				const auto Result = ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee);
				if (Result == EAbilityActivationResult::CannotAffordCost) {
					MACAW_LOG(LogCharacterAbilities, Log, "GA_Demo_MeleeSlash: CannotAffordCost (insufficient mana)");
				} else {
					MACAW_LOG(LogCharacterAbilities, Log, "{}: {}", mEnableFieldJab ? "GA_FieldJab" : "GA_Demo_MeleeSlash", ToString(Result));
				}
				if (mEnableGASPlayerLab) LogDemoPlayerLabStats(ASC, "F");
			}
		}

		Engine::USpringArmComponent* Boom{GetCameraBoom()};
		const FVector2 MouseDelta{Input.GetMouseDelta(Core::EInputRoute::Game)};

		if (Boom != nullptr && (!Stance() || !Stance()->HammerEquipped())) {
			if (!MouseDelta.x && !MouseDelta.y && (Pad.Look.x || Pad.Look.y)) {
				if (!IsLockedOn()) Boom->AddControlYawInput(Pad.Look.x * 150.f * DeltaTime);
				Boom->AddControlPitchInput(Pad.Look.y * 100.f * DeltaTime);
			}
			if (std::fabs(MouseDelta.x) > 0.0001f) {
				if (!IsLockedOn()) Boom->AddControlYawInput(MouseDelta.x * mLookSensitivity);
			}

			if (std::fabs(MouseDelta.y) > 0.0001f) {
				Boom->AddControlPitchInput(-MouseDelta.y * mLookSensitivity);
			}
		}

		UpdateLockOn(Pad.Buttons, Input.WasPressed(Core::EKey::Zero, Core::EInputRoute::Game), DeltaTime);

		if (Input.WasPressed(Core::EKey::C, Core::EInputRoute::Game)) {
			mCrouching = !mCrouching;

			if (mCrouching) {
				mDancing = false;
			}
		}

		if (Input.WasPressed(Core::EKey::G, Core::EInputRoute::Game)) {
			mDancing = !mDancing;

			if (mDancing) {
				mCrouching = false;
			}
		}

		float ForwardInput{};
		float RightInput{};

		if (Input.IsDown(Core::EKey::W, Core::EInputRoute::Game)) {
			ForwardInput += 1.0f;
		}

		if (Input.IsDown(Core::EKey::S, Core::EInputRoute::Game)) {
			ForwardInput -= 1.0f;
		}

		if (Input.IsDown(Core::EKey::D, Core::EInputRoute::Game)) {
			RightInput += 1.0f;
		}

		if (Input.IsDown(Core::EKey::A, Core::EInputRoute::Game)) {
			RightInput -= 1.0f;
		}

		const bool HammerInput = Stance() && Stance()->HammerEquipped();
		if (!ForwardInput && !RightInput) {
			ForwardInput = Pad.Move.y;
			RightInput = Pad.Move.x;
		}
		// 해머는 WASD를 이동에 쓰지 않습니다(W는 모으기). 패드 좌스틱만 이동·조준 방향으로 넘깁니다.
		if (HammerInput) {
			ForwardInput = Pad.Move.y;
			RightInput = Pad.Move.x;
		}
		const bool HasMoveInput{std::fabs(ForwardInput) > 0.0001f || std::fabs(RightInput) > 0.0001f};

		if (HasMoveInput) {
			mDancing = false;
		}

		// 패드는 R1(Xbox RB)을 누르고 있는 동안 키보드 Shift와 같은 달리기 속도를 씁니다.
		const bool Sprinting{Input.IsDown(Core::EKey::Shift, Core::EInputRoute::Game) || Input.IsDown(Core::EKey::LeftShift, Core::EInputRoute::Game) || Input.IsDown(Core::EKey::RightShift, Core::EInputRoute::Game) ||
			(Pad.Buttons & Core::FInput::FPad::RB) != 0};

		if (Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()}) {
			const float TargetSpeed{mCrouching ? mCrouchSpeed : (Sprinting ? mSprintSpeed : mJogSpeed)};
			Movement->SetMaxWalkSpeed(TargetSpeed);
		}

		FVector MoveDirection{};
		if (HasMoveInput && !mDancing) {
			const float CameraYaw{Boom != nullptr ? Boom->GetControlRotation().yaw : FRotator{GetActorTransform().mRotation}.yaw};
			const float YawRadians{CameraYaw * DegreesToRadians};
			const FVector Forward{std::cos(YawRadians), std::sin(YawRadians), 0.0f};
			const FVector Right{-Forward.y, Forward.x, 0.0f};
			MoveDirection = Forward * ForwardInput + Right * RightInput;

			if (MoveDirection.LengthSquared() > 1.0f) {
				MoveDirection = MoveDirection.Normalized();
			}

		}
		if (auto* Ability = Stance()) HunterInput.Keyboard(*Ability, Input, MoveDirection);
		if (Stance() && Stance()->Locked()) { StopJumping(); return; }
		if (HasMoveInput && !mDancing && !(Stance() && Stance()->HammerEquipped())) AddMovementInput(MoveDirection, 1.0f);

		const auto JumpKey = (Stance() && Stance()->Ready()) ? Core::EKey::V : Core::EKey::Space;
		if (!HammerInput && Input.WasPressed(JumpKey, Core::EInputRoute::Game)) {
			mCrouching = false;
			mDancing = false;
			Jump();
		}

		if (Input.WasReleased(JumpKey, Core::EInputRoute::Game)) {
			StopJumping();
		}
	}

	void ATestCharacter::EndPlay() {
		UnbindHunter();
		mCrouching = false;
		mDancing = false;
		Engine::ACharacter::EndPlay();
	}

	const Core::FString& ATestCharacter::GetDefaultMeshPath() const {
		return mDefaultMeshPath;
	}

	bool ATestCharacter::SetDefaultMeshPath(const Core::FString& Path) {
		if (Path.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultMeshPath = Path;

		if (Engine::USkeletalMeshComponent* Mesh{GetMesh()}) {
			Mesh->SetMeshPath(mDefaultMeshPath);
		}

		return true;
	}

	const Core::FString& ATestCharacter::GetDefaultSkeletonPath() const {
		return mDefaultSkeletonPath;
	}

	bool ATestCharacter::SetDefaultSkeletonPath(const Core::FString& Path) {
		if (Path.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultSkeletonPath = Path;

		if (Engine::USkeletalMeshComponent* Mesh{GetMesh()}) {
			Mesh->SetSkeletonPath(mDefaultSkeletonPath);
		}

		return true;
	}

	const Core::FString& ATestCharacter::GetDefaultAnimGraphPath() const {
		return mDefaultAnimGraphPath;
	}

	bool ATestCharacter::SetDefaultAnimGraphPath(const Core::FString& Path) {
		if (Path.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultAnimGraphPath = Path;

		if (Engine::USkeletalMeshComponent* Mesh{GetMesh()}) {
			if (!mDefaultAnimGraphPath.empty()) {
				Mesh->SetAnimClass("UAnimGraphInstance");

				if (Engine::UAnimGraphInstance* Graph{CoreUObject::Cast<Engine::UAnimGraphInstance>(Mesh->GetAnimInstance())}) {
					Graph->SetAnimGraph(mDefaultAnimGraphPath);
				}
			}
		}

		return true;
	}

	float ATestCharacter::GetJogSpeed() const {
		return mJogSpeed;
	}

	bool ATestCharacter::SetJogSpeed(float Speed) {
		if (!std::isfinite(Speed) || Speed <= 0.0f) {
			return false;
		}

		mJogSpeed = Speed;

		return true;
	}

	float ATestCharacter::GetSprintSpeed() const {
		return mSprintSpeed;
	}

	bool ATestCharacter::SetSprintSpeed(float Speed) {
		if (!std::isfinite(Speed) || Speed <= 0.0f) {
			return false;
		}

		mSprintSpeed = Speed;

		return true;
	}

	float ATestCharacter::GetCrouchSpeed() const {
		return mCrouchSpeed;
	}

	bool ATestCharacter::SetCrouchSpeed(float Speed) {
		if (!std::isfinite(Speed) || Speed <= 0.0f) {
			return false;
		}

		mCrouchSpeed = Speed;

		return true;
	}

	float ATestCharacter::GetCameraDistance() const {
		return mCameraDistance;
	}

	bool ATestCharacter::SetCameraDistance(float Distance) {
		if (!std::isfinite(Distance) || Distance < 0.5f) {
			return false;
		}

		mCameraDistance = Distance;

		if (Engine::USpringArmComponent* Boom{GetCameraBoom()}) {
			Boom->SetTargetArmLength(mCameraDistance);
		}

		return true;
	}

	float ATestCharacter::GetCameraTargetHeight() const {
		return mCameraTargetHeight;
	}

	bool ATestCharacter::SetCameraTargetHeight(float Height) {
		if (!std::isfinite(Height)) {
			return false;
		}

		mCameraTargetHeight = Height;

		if (Engine::USpringArmComponent* Boom{GetCameraBoom()}) {
			Boom->SetTargetOffset({0.0f, 0.0f, mCameraTargetHeight});
		}

		return true;
	}

	float ATestCharacter::GetLookSensitivity() const {
		return mLookSensitivity;
	}

	bool ATestCharacter::SetLookSensitivity(float Sensitivity) {
		if (!std::isfinite(Sensitivity) || Sensitivity < 0.0f) {
			return false;
		}

		mLookSensitivity = Sensitivity;

		return true;
	}

	bool ATestCharacter::ShouldAutoActivateCamera() const {
		return mAutoActivateCamera;
	}

	bool ATestCharacter::SetAutoActivateCamera(bool AutoActivate) {
		mAutoActivateCamera = AutoActivate;

		return true;
	}

	void ATestCharacter::ApplyDefaultCharacterAssets() {
		Engine::USkeletalMeshComponent* Mesh{GetMesh()};

		if (Mesh == nullptr) {
			return;
		}

		if (Mesh->GetMeshPath().empty() && !mDefaultMeshPath.empty()) {
			Mesh->SetMeshPath(mDefaultMeshPath);
		}

		if (Mesh->GetSkeletonPath().empty() && !mDefaultSkeletonPath.empty()) {
			Mesh->SetSkeletonPath(mDefaultSkeletonPath);
		}

		if (!mDefaultAnimGraphPath.empty()) {
			if (Mesh->GetAnimClass().empty()) {
				Mesh->SetAnimClass("UAnimGraphInstance");
			}

			if (Engine::UAnimGraphInstance* Graph{CoreUObject::Cast<Engine::UAnimGraphInstance>(Mesh->GetAnimInstance())}) {
				if (Graph->GetAnimGraph().empty()) {
					Graph->SetAnimGraph(mDefaultAnimGraphPath);
				}
			}
		}
	}

	void ATestCharacter::UpdateAnimationParameters() {
		Engine::USkeletalMeshComponent* Mesh{GetMesh()};
		const Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()};

		if (Mesh == nullptr || Movement == nullptr) {
			return;
		}

		const FVector& Velocity{Movement->GetVelocity()};
		const float HorizontalSpeed{std::hypot(Velocity.x, Velocity.y)};
		const bool IsInAir{Movement->IsFalling()};
		const Engine::USpringArmComponent* Boom{GetCameraBoom()};
		const float PitchDegrees{Boom != nullptr ? Boom->GetControlRotation().pitch : 0.0f};

		Mesh->SetAnimGraphFloat("Speed", HorizontalSpeed);
		Mesh->SetAnimGraphFloat("VerticalSpeed", Velocity.z);
		Mesh->SetAnimGraphFloat("AimPitch", std::clamp(PitchDegrees / 35.0f, -1.0f, 1.0f));
		Mesh->SetAnimGraphFloat("AimWeight", std::clamp(1.0f - HorizontalSpeed / 5.0f, 0.45f, 1.0f));
		Mesh->SetAnimGraphBool("IsInAir", IsInAir);
		Mesh->SetAnimGraphBool("IsCrouching", mCrouching);
		Mesh->SetAnimGraphBool("IsSwimming", false);
		Mesh->SetAnimGraphBool("IsAiming", false);
		Mesh->SetAnimGraphBool("WantsAction", false);
		Mesh->SetAnimGraphBool("IsDancing", mDancing);
		const auto* ASC = UAbilitySystemComponent::Find(this);
		const bool Dead = ASC && ASC->HasMatchingGameplayTag(TAG_Demo_State_Dead);
		Mesh->SetAnimGraphBool("IsDead", Dead);
		Mesh->SetAnimGraphBool("WantsHit", !Dead && ASC && ASC->HasMatchingGameplayTag(TAG_Demo_State_Stunned));
	}

}
