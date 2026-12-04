/**
 * @file APawn.cpp
 * @brief Pawn 이동 입력의 누적과 소비를 처리합니다.
 * @ingroup Engine
 */

#include "Engine/APawn.h"
#include "Engine/APlayerController.h"

namespace Engine {

    void APawn::AddMovementInput(const FVector& WorldDirection, float ScaleValue) {
        const FVector Sum{mPendingMovementInput + WorldDirection * ScaleValue};

        if (Sum.IsFinite()) {
            mPendingMovementInput = Sum;
        }
    }

    FVector APawn::GetPendingMovementInputVector() const {
        return mPendingMovementInput;
    }

    FVector APawn::GetLastMovementInputVector() const {
        return mLastMovementInput;
    }

    FVector APawn::ConsumeMovementInputVector() {
        mLastMovementInput = mPendingMovementInput;
        mPendingMovementInput = {};

        return mLastMovementInput;
    }

	bool APawn::ShouldAutoPossessPlayer() const {
		return mAutoPossessPlayer;
	}

	void APawn::SetAutoPossessPlayer(bool AutoPossess) {
		mAutoPossessPlayer = AutoPossess;
	}

    APlayerState* APawn::GetPlayerState() const {
        auto* Controller = mController.Get();
        return Controller && UsesPlayerState() ? Controller->GetPlayerState() : nullptr;
    }

    void APawn::EndPlay() {
        if (auto* Controller = mController.Get()) Controller->UnPossess();
        mPendingMovementInput = {};
        mLastMovementInput = {};

        Engine::AActor::EndPlay();
    }

}
