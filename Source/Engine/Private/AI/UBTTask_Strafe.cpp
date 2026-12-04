#include "Engine/AI/UBTTask_Strafe.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Engine/ACharacter.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UBlackboardComponent.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdlib>
#include <random>
#include <utility>

namespace Engine {
    namespace {

        constexpr float CloseAttackDistance = 1.8f;
        constexpr float SideInputChangeRate = 2.5f;
        constexpr float MaxRetreatInput = 0.08f;
        constexpr float RadiansToDegrees = 180.0f / std::numbers::pi_v<float>;

        struct FStrafeTaskMemory {
            float Distance = 0.0f;
            float MovingSeconds = 0.0f;
            bool OrientToMovement = false;
            float CurrentSideInput = 0.0f;
            float DesiredSideInput = 0.0f;
            float NextDirectionTime = 0.0f;
            float ApproachTime = 0.0f;
        };

        std::mt19937& GetStrafeRandom() {
            static thread_local std::mt19937 Random = [] {
                size_t Size{};
                // A fixed seed makes keyboard replays reproducible. Live AI keeps its random strafe.
                if (!_wgetenv_s(&Size, nullptr, 0, L"MACAW_REPLAY") && Size > 1) return std::mt19937{15u};
                return std::mt19937{std::random_device{}()};
            }();
            return Random;
        }

        void ChooseStrafeDirection(FStrafeTaskMemory& State) {
            std::mt19937& Random = GetStrafeRandom();
            std::uniform_real_distribution<float> Duration{0.55f, 1.45f};
            std::uniform_real_distribution<float> Strength{0.35f, 0.65f};
            std::bernoulli_distribution MoveRight{0.5};
            State.DesiredSideInput = Strength(Random) * (MoveRight(Random) ? 1.0f : -1.0f);
            State.NextDirectionTime = State.MovingSeconds + Duration(Random);
        }

        FVector GetHorizontalOffset(const Engine::ACharacter& Character, const Engine::AActor& Target) {
            const FVector Offset = Target.GetActorLocation() - Character.GetActorLocation();
            return {Offset.x, Offset.y, 0.0f};
        }

        // NavMesh 질의는 목표점이 표면에서 수직 허용 범위 안에 있어야 하므로 캡슐 중심 대신 발 위치를 사용합니다.
        FVector GetFeetLocation(const Engine::AActor& Target) {
            const Engine::ACharacter* TargetCharacter{CoreUObject::Cast<Engine::ACharacter>(&Target)};
            const Engine::UCapsuleComponent* Capsule{TargetCharacter != nullptr ? TargetCharacter->GetCapsuleComponent() : nullptr};
            return Capsule != nullptr
                ? Target.GetActorLocation() - FVector{0.0f, 0.0f, Capsule->GetScaledCapsuleHalfHeight().GetBase()}
                : Target.GetActorLocation();
        }

    }

    Asset::EBTNodeResult UBTTask_Strafe::ExecuteTask(const Asset::FBTTaskContext& Context) const {
        Engine::ACharacter* Character = CoreUObject::Cast<Engine::ACharacter>(Context.Owner);
        if (Character == nullptr || Character->GetCharacterMovement() == nullptr) {
            return Asset::EBTNodeResult::Failed;
        }

        const Engine::AActor* Target = Character->GetWorld()->GetInputTarget();
        if (Target == nullptr || Target == Character) {
            return Asset::EBTNodeResult::Failed;
        }

        const float Distance = GetHorizontalOffset(*Character, *Target).Length();
        if (Distance <= CloseAttackDistance) {
            Context.Blackboard->SetValueAsVector(Core::FName("TargetLocation"), GetFeetLocation(*Target));
            return Asset::EBTNodeResult::Succeeded;
        }

        Engine::UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
        std::uniform_real_distribution<float> ApproachDelay{0.8f, 3.2f};
        std::shared_ptr<FStrafeTaskMemory> State = std::make_shared<FStrafeTaskMemory>();
        State->Distance = Distance;
        State->OrientToMovement = Movement->ShouldOrientRotationToMovement();
        State->ApproachTime = ApproachDelay(GetStrafeRandom());
        Context.TaskMemory = State;
        Movement->SetOrientRotationToMovement(false);
        return Asset::EBTNodeResult::InProgress;
    }

    Asset::EBTNodeResult UBTTask_Strafe::TickTask(const Asset::FBTTaskContext& Context, float ElapsedSeconds, float DeltaTime) const {
        const std::shared_ptr<FStrafeTaskMemory> State = std::static_pointer_cast<FStrafeTaskMemory>(Context.TaskMemory);
        Engine::ACharacter* Character = CoreUObject::Cast<Engine::ACharacter>(Context.Owner);
        const Engine::AActor* Target = Character->GetWorld()->GetInputTarget();
        if (Target == nullptr || Target == Character) {
            AbortTask(Context);
            return Asset::EBTNodeResult::Failed;
        }

        const FVector Offset = GetHorizontalOffset(*Character, *Target);
        const float Distance = Offset.Length();
        if (ElapsedSeconds >= State->ApproachTime || Distance <= CloseAttackDistance) {
            Context.Blackboard->SetValueAsVector(Core::FName("TargetLocation"), GetFeetLocation(*Target));

            AbortTask(Context);
            return Asset::EBTNodeResult::Succeeded;
        }

        const FVector Forward = Offset / Distance;
        FTransform Transform = Character->GetActorTransform();
        const FRotator Facing = FRotator{Transform.mRotation};
        const float TargetYaw = std::atan2(Forward.y, Forward.x) * RadiansToDegrees;
        const float YawError = std::remainder(TargetYaw - Facing.yaw, 360.0f);
        const float MaxTurn = std::max(0.0f, Character->GetCharacterMovement()->GetRotationRateYaw() * DeltaTime);
        if (std::abs(YawError) > 0.01f) {
            Transform.mRotation = FQuat{FRotator{0.0f, Facing.yaw + std::clamp(YawError, -MaxTurn, MaxTurn), 0.0f}};
            Character->SetActorTransform(Transform);
        }

        const float FacingScale = std::clamp((40.0f - std::abs(YawError)) / 25.0f, 0.0f, 1.0f);
        if (FacingScale > 0.0f) {
            if (State->MovingSeconds >= State->NextDirectionTime) {
                ChooseStrafeDirection(*State);
            }

            const FVector Right = FVector{-Forward.y, Forward.x, 0.0f};
            const float DistanceInput = std::clamp(Distance - State->Distance, -MaxRetreatInput, 0.3f);
            const float MaxInputChange = SideInputChangeRate * DeltaTime;
            const float InputDelta = State->DesiredSideInput - State->CurrentSideInput;
            State->CurrentSideInput += std::clamp(InputDelta, -MaxInputChange, MaxInputChange);
            Character->AddMovementInput((Right * State->CurrentSideInput + Forward * DistanceInput) * FacingScale);
            State->MovingSeconds += DeltaTime;
        }

        return Asset::EBTNodeResult::InProgress;
    }

    void UBTTask_Strafe::AbortTask(const Asset::FBTTaskContext& Context) const {
        const std::shared_ptr<FStrafeTaskMemory> State = std::static_pointer_cast<FStrafeTaskMemory>(std::move(Context.TaskMemory));
        Engine::ACharacter* Character = CoreUObject::Cast<Engine::ACharacter>(Context.Owner);
        Engine::UCharacterMovementComponent* Movement = Character != nullptr ? Character->GetCharacterMovement() : nullptr;
        if (State && Movement != nullptr) {
            Movement->SetOrientRotationToMovement(State->OrientToMovement);
            Movement->StopMovementImmediately();
        }
    }

}
