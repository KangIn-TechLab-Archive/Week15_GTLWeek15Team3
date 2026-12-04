#include "Engine/AbilitySystem/GA_Approach.h"

#include "Engine/AActor.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/UWorld.h"

#include <random>

namespace Engine {

    GA_Approach::GA_Approach() {
        AbilityTags.AddTag(TAG_Character_Ability_Approach);
        ActivationBlockedTags.AddTag(TAG_Character_State_Attacking);
        ActivationBlockedTags.AddTag(TAG_Character_State_Dodging);
        ActivationBlockedTags.AddTag(TAG_Character_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_Character_State_Dead);
        ActivationBlockedTags.AddTag(TAG_State_Dead);
    }

    EAbilityActivationResult GA_Approach::CanActivateAbility() const {
        const EAbilityActivationResult Result = UGameplayAbility::CanActivateAbility();
        if (Result != EAbilityActivationResult::Success) {
            return Result;
        }

        const AActor* Avatar = GetAvatarActor();
        const UWorld* World = Avatar->GetWorld();
        if (World->GetTimeSeconds() < mReadyAt) {
            return EAbilityActivationResult::OnCooldown;
        }

        const AActor* Target = World->GetInputTarget();
        if (Target == nullptr || Target == Avatar || Target->IsPendingDestroy()) {
            return EAbilityActivationResult::Failed;
        }

        // The clip travels 7.5 m and should finish 2 m from the player.
        constexpr float MinimumDistance = 4.0f;
        constexpr float MaximumDistance = 9.5f;
        const FVector Offset = Target->GetActorLocation() - Avatar->GetActorLocation();
        const float DistanceSquared = Offset.x * Offset.x + Offset.y * Offset.y;
        return DistanceSquared >= MinimumDistance * MinimumDistance && DistanceSquared <= MaximumDistance * MaximumDistance ? EAbilityActivationResult::Success : EAbilityActivationResult::Failed;
    }

    void GA_Approach::ActivateAbility(const FGameplayEventData*) {
        static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
        std::bernoulli_distribution ShouldApproach{0.30};
        if (!ShouldApproach(Random) || !CommitAbility() || !SetAnimationStateBool("Approaching", true)) {
            CancelAbility();
            return;
        }

        ListenForGameplayEvent(TAG_Character_Event_Approach_End, &GA_Approach::OnApproachEnd);
        mReadyAt = GetAvatarActor()->GetWorld()->GetTimeSeconds() + 5.0f;
    }

    void GA_Approach::OnApproachEnd(const FGameplayEventData&) {
        EndAbility();
    }

}
