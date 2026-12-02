#pragma once

#include "Core/Math/FVector.h"
#include "Engine/Component/UActorComponent.h"
#include "UPathFollowingComponent.generated.h"

namespace Engine {

	class ACharacter;

	UCLASS()
	class UPathFollowingComponent final : public Engine::UActorComponent {
		GENERATED_BODY()

	public:
		UPathFollowingComponent();

	public:
		bool RequestMove(Engine::ACharacter& Character, const FVector& Goal);
		void Advance(Engine::ACharacter& Character, float DeltaTime);
		void CancelMove();

	private:
		Core::TArray<FVector> mPoints{};
		Index_t mPointIndex{};
		float mBestDistance{};
		float mTimeWithoutProgress{};
	};

}
