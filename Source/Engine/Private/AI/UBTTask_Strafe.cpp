#include "Engine/AI/UBTTask_Strafe.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Engine/ACharacter.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UBlackboardComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <utility>

namespace Engine {
    namespace {

        constexpr float CloseAttackDistance = 1.8f;
        constexpr float StrafeDuration = 50.0f / 30.0f;
        constexpr float ForwardStepDuration = 52.0f / 30.0f;
        constexpr float ForwardStepDistance = 1.79f;
        constexpr float RadiansToDegrees = 180.0f / std::numbers::pi_v<float>;

        struct FStrafeTaskMemory {
            float MoveEndTime = 0.0f;
            bool OrientToMovement = false;
            bool StartedStrafe = false;
            bool StartedForwardStep = false;
            bool Approaching = false;
        };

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
        if (Distance <= CloseAttackDistance || Distance > 9.5f || Character->GetMesh() == nullptr) {
            Context.Blackboard->SetValueAsVector(Core::FName("TargetLocation"), GetFeetLocation(*Target));
            return Asset::EBTNodeResult::Succeeded;
        }

        Engine::UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
        std::shared_ptr<FStrafeTaskMemory> State = std::make_shared<FStrafeTaskMemory>();
        State->OrientToMovement = Movement->ShouldOrientRotationToMovement();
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

        Engine::UAbilitySystemComponent* AbilitySystem = Engine::UAbilitySystemComponent::Find(Character);
        if (State->Approaching && AbilitySystem != nullptr && AbilitySystem->IsAbilityActive(TAG_Character_Ability_Approach)) {
            return Asset::EBTNodeResult::InProgress;
        }

        if (AbilitySystem != nullptr && (AbilitySystem->HasMatchingGameplayTag(TAG_Character_State_Attacking)
            || AbilitySystem->HasMatchingGameplayTag(TAG_Character_State_Stunned)
            || AbilitySystem->IsAbilityActive(TAG_Character_Ability_Approach)
            || AbilitySystem->IsAbilityActive(TAG_Character_Ability_Dodge))) {
            Character->GetMesh()->SetAnimGraphInt("CombatMoveIndex", 0);
            State->MoveEndTime = 0.0f;
            Character->ConsumeMovementInputVector();
            return Asset::EBTNodeResult::InProgress;
        }

        const FVector Offset = GetHorizontalOffset(*Character, *Target);
        const float Distance = Offset.Length();
        Engine::USkeletalMeshComponent* Mesh = Character->GetMesh();
        if (ElapsedSeconds < State->MoveEndTime) {
            return Asset::EBTNodeResult::InProgress;
        }

        if (!State->Approaching && Distance > CloseAttackDistance && Distance <= 9.5f && !State->StartedForwardStep) {
            const float TargetYaw = std::atan2(Offset.y, Offset.x) * RadiansToDegrees;
            FTransform Transform = Character->GetActorTransform();
            const FRotator Facing = FRotator{Transform.mRotation};
            const float YawError = std::remainder(TargetYaw - Facing.yaw, 360.0f);
            if (std::abs(YawError) > 15.0f) {
                Mesh->SetAnimGraphInt("CombatMoveIndex", 0);
                const float MaxTurn = std::max(0.0f, Character->GetCharacterMovement()->GetRotationRateYaw() * DeltaTime);
                Transform.mRotation = FQuat{FRotator{0.0f, Facing.yaw + std::clamp(YawError, -MaxTurn, MaxTurn), 0.0f}};
                Character->SetActorTransform(Transform);
                return Asset::EBTNodeResult::InProgress;
            }
        }

        if (!State->StartedStrafe && Distance > CloseAttackDistance && Distance <= 9.5f) {
            static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
            std::bernoulli_distribution MoveRight{0.5};
            State->StartedStrafe = true;
            Character->ConsumeMovementInputVector();
            Character->GetCharacterMovement()->StopMovementImmediately();
            if (Mesh->SetAnimGraphInt("CombatMoveIndex", MoveRight(Random) ? 2 : 1)) {
                State->MoveEndTime = ElapsedSeconds + StrafeDuration;
                return Asset::EBTNodeResult::InProgress;
            }
        }

        if (!State->Approaching && !State->StartedForwardStep && Distance >= CloseAttackDistance + ForwardStepDistance && Distance <= 4.5f
            && Mesh->SetAnimGraphInt("CombatMoveIndex", 3)) {
            State->StartedForwardStep = true;
            State->MoveEndTime = ElapsedSeconds + ForwardStepDuration;
            return Asset::EBTNodeResult::InProgress;
        }

        Mesh->SetAnimGraphInt("CombatMoveIndex", 0);
        Context.Blackboard->SetValueAsVector(Core::FName("TargetLocation"), GetFeetLocation(*Target));
        Character->GetCharacterMovement()->SetOrientRotationToMovement(State->OrientToMovement);
        if (!State->Approaching && !State->StartedForwardStep && Distance > CloseAttackDistance && AbilitySystem != nullptr
            && AbilitySystem->TryActivateAbilityByTag(TAG_Character_Ability_Approach) == Engine::EAbilityActivationResult::Success
            && AbilitySystem->IsAbilityActive(TAG_Character_Ability_Approach)) {
            State->Approaching = true;
            return Asset::EBTNodeResult::InProgress;
        }
        return Asset::EBTNodeResult::Succeeded;
    }

    void UBTTask_Strafe::AbortTask(const Asset::FBTTaskContext& Context) const {
        const std::shared_ptr<FStrafeTaskMemory> State = std::static_pointer_cast<FStrafeTaskMemory>(std::move(Context.TaskMemory));
        Engine::ACharacter* Character = CoreUObject::Cast<Engine::ACharacter>(Context.Owner);
        Engine::UCharacterMovementComponent* Movement = Character != nullptr ? Character->GetCharacterMovement() : nullptr;
        if (State && Movement != nullptr) {
            if (State->Approaching) {
                Engine::UAbilitySystemComponent* AbilitySystem = Engine::UAbilitySystemComponent::Find(Character);
                Engine::FGameplayAbilitySpec* Spec = AbilitySystem != nullptr ? AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Approach) : nullptr;
                if (Spec != nullptr && Spec->Instance->IsActive()) {
                    Spec->Instance->CancelAbility();
                }
            }
            if (Engine::USkeletalMeshComponent* Mesh = Character->GetMesh()) {
                Mesh->SetAnimGraphInt("CombatMoveIndex", 0);
            }
            Movement->SetOrientRotationToMovement(State->OrientToMovement);
            Character->ConsumeMovementInputVector();
            Movement->StopMovementImmediately();
        }
    }

}
