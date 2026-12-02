#include "Engine/Component/UPathFollowingComponent.h"

#include "Engine/ACharacter.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace Engine {

	namespace {
		constexpr float CornerRadius{0.08f};
		constexpr float AcceptanceRadius{0.15f};
		constexpr float HeightTolerance{0.45f};
		constexpr float ProgressDistance{0.025f};
		constexpr float BlockedTime{1.0f};

		FVector GetFeetLocation(const Engine::UCapsuleComponent& Capsule) {
			return Capsule.GetWorldMatrix().TransformPosition({}) - FVector{0.0f, 0.0f, Capsule.GetScaledCapsuleHalfHeight().GetBase()};
		}
	}

	UPathFollowingComponent::UPathFollowingComponent() {
		GetPrimaryComponentTick().SetCanEverTick(false);
	}

	bool UPathFollowingComponent::RequestMove(Engine::ACharacter& Character, const FVector& Goal) {
		const auto* Capsule{Character.GetCapsuleComponent()};
		const auto* World{Character.GetWorld()};
		const auto* Navigation{World != nullptr ? World->GetSubsystem<Engine::UNavigationSystem>() : nullptr};
		if (Capsule == nullptr || Navigation == nullptr || Character.GetCharacterMovement() == nullptr) {
			return false;
		}

		Engine::FNavigationPath Path{Navigation->FindPath(GetFeetLocation(*Capsule), Goal)};
		if (Path.mStatus != Engine::ENavigationPathStatus::Complete || Path.mPoints.empty()) {
			return false;
		}

		mPoints = std::move(Path.mPoints);
		mPointIndex = 0;
		mBestDistance = std::numeric_limits<float>::infinity();
		mTimeWithoutProgress = 0.0f;
		return true;
	}

	void UPathFollowingComponent::Advance(Engine::ACharacter& Character, float DeltaTime) {
		if (mPoints.empty() || DeltaTime <= 0.0f) {
			return;
		}

		const auto* Capsule{Character.GetCapsuleComponent()};
		auto* Movement{Character.GetCharacterMovement()};
		const auto* World{Character.GetWorld()};
		if (Capsule == nullptr || Movement == nullptr || World == nullptr) {
			CancelMove();
			return;
		}

		const FVector FeetLocation{GetFeetLocation(*Capsule)};
		for (; mPointIndex < mPoints.size(); ++mPointIndex) {
			const FVector Offset{mPoints[mPointIndex] - FeetLocation};
			const FVector Direction{Offset.x, Offset.y, 0.0f};
			const float Distance{Direction.Length()};
			const float Radius{mPointIndex + 1 == mPoints.size() ? AcceptanceRadius : CornerRadius};
			if (Distance <= Radius && std::abs(Offset.z) <= HeightTolerance) {
				mBestDistance = std::numeric_limits<float>::infinity();
				mTimeWithoutProgress = 0.0f;
				continue;
			}

			const float DistanceToPoint{Offset.Length()};
			if (DistanceToPoint + ProgressDistance < mBestDistance) {
				mBestDistance = DistanceToPoint;
				mTimeWithoutProgress = 0.0f;
			} else {
				const auto* Settings{World->GetWorldSettings()};
				const float TimeDilation{Settings != nullptr ? Settings->GetTimeDilation() : 1.0f};
				mTimeWithoutProgress += DeltaTime * TimeDilation;
			}

			if (mTimeWithoutProgress >= BlockedTime) {
				CancelMove();
				return;
			}

			const float MaxSpeed{Movement->GetMaxWalkSpeed()};
			if (Distance > 0.0f && MaxSpeed > 0.0f) {
				const float Deceleration{std::min(Movement->GetMaxAcceleration(), Movement->GetBrakingDecelerationWalking())};
				const float Speed{Deceleration > 0.0f ? std::sqrt(2.0f * Deceleration * Distance) : MaxSpeed};
				Character.AddMovementInput(Direction / Distance, std::min(Speed / MaxSpeed, 1.0f));
			}
			return;
		}

		CancelMove();
		if (Movement->IsMovingOnGround()) {
			Movement->StopMovementImmediately();
		}
	}

	void UPathFollowingComponent::CancelMove() {
		mPoints.clear();
		mPointIndex = 0;
		mBestDistance = 0.0f;
		mTimeWithoutProgress = 0.0f;
	}

}
