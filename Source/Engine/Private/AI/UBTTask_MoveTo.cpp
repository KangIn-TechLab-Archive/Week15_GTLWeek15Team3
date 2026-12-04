#include "Engine/AI/UBTTask_MoveTo.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Core/Log/Log.h"
#include "Engine/ACharacter.h"
#include "Engine/Component/UBlackboardComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>

namespace Engine {

    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogBTMoveTo, Log, All);
        constexpr float RepathInterval = 0.2f;
        constexpr float DirectMoveRetryInterval = 0.5f;
        constexpr float DirectMoveHeightTolerance = 0.5f;
        constexpr float RepathDistance = 0.25f;
        constexpr float ApproachMargin = 0.2f;
        constexpr float MaxChaseSeconds = 4.0f;
        constexpr float ChaseStallSeconds = 1.25f;
        constexpr float ChaseProgressDistance = 0.25f;

        struct FMoveToTaskMemory {
            FVector LastTargetFeet;
            float LastRequestTime = 0.0f;
            float ProgressDistance = 0.0f;
            float LastProgressTime = 0.0f;
            bool HasPath = false;
            float ApproachDistance = 0.0f;
        };

        const Engine::ACharacter* GetPlayerTarget(Engine::ACharacter& Character) {
            const Engine::ACharacter* Player = CoreUObject::Cast<Engine::ACharacter>(Character.GetWorld()->GetInputTarget());
            return Player != &Character ? Player : nullptr;
        }

        FVector GetHorizontalOffset(const Engine::ACharacter& Character, const Engine::ACharacter& Player) {
            const FVector Offset = Character.GetActorLocation() - Player.GetActorLocation();
            return {Offset.x, Offset.y, 0.0f};
        }

        FVector GetTargetFeet(const Engine::ACharacter& Player) {
            return Player.GetActorLocation() - FVector{0.0f, 0.0f, Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase()};
        }

        FVector GetApproachGoal(const FVector& TargetFeet, const FVector& Offset, float Distance, float ApproachDistance) {
            const float StopDistance = std::max(ApproachDistance - ApproachMargin, 0.0f);
            return TargetFeet + Offset * (StopDistance / Distance);
        }

        void FinishPlayerApproach(Engine::ACharacter& Character, Engine::UPathFollowingComponent& PathFollowing, float Distance, float ApproachDistance) {
            PathFollowing.CancelMove();
            Character.ConsumeMovementInputVector();
            if (Character.GetCharacterMovement()->IsMovingOnGround()) {
                Character.GetCharacterMovement()->StopMovementImmediately();
            }
            MACAW_LOG(LogBTMoveTo, Log, "Player approach complete: distance={}, attack range={}", Distance, ApproachDistance);
        }
    }

    Asset::EBTNodeResult UBTTask_MoveTo::ExecuteTask(const Asset::FBTTaskContext& Context) const {
        Engine::ACharacter* Character = CoreUObject::Cast<Engine::ACharacter>(Context.Owner);
        if (Character == nullptr) {
            return Asset::EBTNodeResult::Failed;
        }

        FVector Goal{};
        Engine::UPathFollowingComponent* PathFollowing = Character->GetComponentByClass<Engine::UPathFollowingComponent>();
        if (PathFollowing == nullptr) {
            return Asset::EBTNodeResult::Failed;
        }

        if (mPlayerApproachDistance > 0.0f) {
            const Engine::ACharacter* Player = GetPlayerTarget(*Character);
            if (Player == nullptr || Player->GetCapsuleComponent() == nullptr) {
                return Asset::EBTNodeResult::Failed;
            }

            const FVector Offset = GetHorizontalOffset(*Character, *Player);
            const float Distance = Offset.Length();
            float ApproachDistance = mPlayerApproachDistance;
            if (mPlayerApproachDistanceProvider) {
                ApproachDistance = mPlayerApproachDistanceProvider(mPlayerApproachDistance, true);
                if (ApproachDistance <= 0.0f) {
                    ApproachDistance = mPlayerApproachDistanceProvider(mPlayerApproachDistance, false);
                }
            }
            if (ApproachDistance <= 0.0f) {
                return Asset::EBTNodeResult::Failed;
            }

            if (Distance <= ApproachDistance) {
                FinishPlayerApproach(*Character, *PathFollowing, Distance, ApproachDistance);
                return Asset::EBTNodeResult::Succeeded;
            }

            const FVector TargetFeet = GetTargetFeet(*Player);
            Goal = GetApproachGoal(TargetFeet, Offset, Distance, ApproachDistance);
            if (!Goal.IsFinite()) {
                return Asset::EBTNodeResult::Failed;
            }

            std::shared_ptr<FMoveToTaskMemory> State = std::make_shared<FMoveToTaskMemory>();
            State->LastTargetFeet = TargetFeet;
            State->ProgressDistance = Distance;
            State->ApproachDistance = ApproachDistance;
            State->HasPath = PathFollowing->RequestMove(*Character, Goal);
            Context.TaskMemory = State;
            return Asset::EBTNodeResult::InProgress;
        } else if (Context.Blackboard == nullptr || !Context.Blackboard->TryGetValueAsVector(mGoalKey, Goal)) {
            return Asset::EBTNodeResult::Failed;
        }

        if (!Goal.IsFinite()) {
            return Asset::EBTNodeResult::Failed;
        }

        return PathFollowing->RequestMove(*Character, Goal) ? Asset::EBTNodeResult::InProgress : Asset::EBTNodeResult::Failed;
    }

    Asset::EBTNodeResult UBTTask_MoveTo::TickTask(const Asset::FBTTaskContext& Context, float ElapsedSeconds, float DeltaTime) const {
        Engine::ACharacter* Character = CoreUObject::Cast<Engine::ACharacter>(Context.Owner);
        Engine::UPathFollowingComponent* PathFollowing = Character != nullptr ? Character->GetComponentByClass<Engine::UPathFollowingComponent>() : nullptr;
        if (PathFollowing == nullptr) {
            return Asset::EBTNodeResult::Failed;
        }

        if (mPlayerApproachDistance > 0.0f) {
            const Engine::ACharacter* Player = GetPlayerTarget(*Character);
            if (Player == nullptr || Player->GetCapsuleComponent() == nullptr) {
                PathFollowing->CancelMove();
                return Asset::EBTNodeResult::Failed;
            }

            FMoveToTaskMemory& State = *std::static_pointer_cast<FMoveToTaskMemory>(Context.TaskMemory);
            float ApproachDistance = State.ApproachDistance;
            const FVector Offset = GetHorizontalOffset(*Character, *Player);
            const float Distance = Offset.Length();
            if (Distance > ApproachDistance && mPlayerApproachDistanceProvider) {
                const float ReadyAttackDistance = mPlayerApproachDistanceProvider(mPlayerApproachDistance, true);
                if (ReadyAttackDistance > 0.0f) {
                    ApproachDistance = ReadyAttackDistance;
                }
            }
            if (Distance <= ApproachDistance) {
                FinishPlayerApproach(*Character, *PathFollowing, Distance, ApproachDistance);
                return Asset::EBTNodeResult::Succeeded;
            }

            if (State.ProgressDistance - Distance >= ChaseProgressDistance) {
                State.ProgressDistance = Distance;
                State.LastProgressTime = ElapsedSeconds;
            }

            const bool TimeLimitReached = ElapsedSeconds >= MaxChaseSeconds;
            if (TimeLimitReached || ElapsedSeconds - State.LastProgressTime >= ChaseStallSeconds) {
                PathFollowing->CancelMove();
                Character->ConsumeMovementInputVector();
                if (Character->GetCharacterMovement()->IsMovingOnGround()) {
                    Character->GetCharacterMovement()->StopMovementImmediately();
                }
                MACAW_LOG(LogBTMoveTo, Log, "Chase ended: reason={}, distance={}", TimeLimitReached ? "TimeLimit" : "NoProgress", Distance);
                return Asset::EBTNodeResult::Failed;
            }

            const FVector TargetFeet = GetTargetFeet(*Player);
            if (!State.HasPath) {
                if (ElapsedSeconds - State.LastRequestTime >= DirectMoveRetryInterval) {
                    State.LastRequestTime = ElapsedSeconds;
                    State.HasPath = PathFollowing->RequestMove(*Character, GetApproachGoal(TargetFeet, Offset, Distance, ApproachDistance));
                    State.LastTargetFeet = TargetFeet;
                }

                if (!State.HasPath) {
                    if (!Character->GetCharacterMovement()->IsMovingOnGround() || std::abs(TargetFeet.z - GetTargetFeet(*Character).z) > DirectMoveHeightTolerance) {
                        return Asset::EBTNodeResult::Failed;
                    }

                    Character->AddMovementInput(-Offset / Distance);
                    return Asset::EBTNodeResult::InProgress;
                }
            }

            const float TargetShiftSquared = (TargetFeet - State.LastTargetFeet).LengthSquared();
            if (ElapsedSeconds - State.LastRequestTime >= RepathInterval && TargetShiftSquared >= RepathDistance * RepathDistance) {
                State.LastRequestTime = ElapsedSeconds;
                if (PathFollowing->RequestMove(*Character, GetApproachGoal(TargetFeet, Offset, Distance, ApproachDistance))) {
                    State.LastTargetFeet = TargetFeet;
                }
            }

            const Engine::EPathFollowingStatus Status = PathFollowing->Advance(*Character, DeltaTime);
            if (Status == Engine::EPathFollowingStatus::Moving) {
                return Asset::EBTNodeResult::InProgress;
            }

            constexpr float RetryTargetShift = 0.01f;
            if ((TargetFeet - State.LastTargetFeet).LengthSquared() >= RetryTargetShift * RetryTargetShift && PathFollowing->RequestMove(*Character, GetApproachGoal(TargetFeet, Offset, Distance, ApproachDistance))) {
                State.LastTargetFeet = TargetFeet;
                State.LastRequestTime = ElapsedSeconds;
                return Asset::EBTNodeResult::InProgress;
            }

            return Asset::EBTNodeResult::Failed;
        }

        const Engine::EPathFollowingStatus Status = PathFollowing->Advance(*Character, DeltaTime);
        if (Status == Engine::EPathFollowingStatus::Moving) {
            return Asset::EBTNodeResult::InProgress;
        }

        return Status == Engine::EPathFollowingStatus::Arrived ? Asset::EBTNodeResult::Succeeded : Asset::EBTNodeResult::Failed;
    }

    void UBTTask_MoveTo::AbortTask(const Asset::FBTTaskContext& Context) const {
        Engine::UPathFollowingComponent* PathFollowing = Context.Owner != nullptr ? Context.Owner->GetComponentByClass<Engine::UPathFollowingComponent>() : nullptr;
        if (PathFollowing != nullptr) {
            PathFollowing->CancelMove();
        }
    }

}
