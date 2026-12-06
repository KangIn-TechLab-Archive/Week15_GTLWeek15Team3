#include "Engine/AbilitySystem/GA_WaterfowlDance.h"

#include "Engine/AActor.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/UWorld.h"
#include "CoreUObject/Reflection/Cast.h"

namespace Engine {

    GA_WaterfowlDance::GA_WaterfowlDance() {
        AbilityTags.AddTag(TAG_Character_Ability_Attack_WaterfowlDance);
        ActivationOwnedTags.AddTag(TAG_Character_State_Attacking);
        ActivationBlockedTags.AddTag(TAG_Character_State_Attacking);
        ActivationBlockedTags.AddTag(TAG_Character_State_Dodging);
        ActivationBlockedTags.AddTag(TAG_Character_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_Character_State_Dead);
        ActivationBlockedTags.AddTag(TAG_State_Dead);
        BlockAbilitiesWithTag.AddTag(TAG_Character_Ability_Attack);
    }

    EAbilityActivationResult GA_WaterfowlDance::CanActivateAbility() const {
        const EAbilityActivationResult BaseResult = UGameplayAbility::CanActivateAbility();
        if (BaseResult != EAbilityActivationResult::Success) {
            return BaseResult;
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

        const AEnemyCharacter* Enemy = CoreUObject::Cast<AEnemyCharacter>(Avatar);
        if (Enemy != nullptr && Enemy->IsPatternTestMode()) {
            return EAbilityActivationResult::Success;
        }

        constexpr float MinimumDistance = 12.0f;
        constexpr float MaximumDistance = 28.0f;
        const FVector Offset = Target->GetActorLocation() - Avatar->GetActorLocation();
        const float DistanceSquared = Offset.x * Offset.x + Offset.y * Offset.y;
        return DistanceSquared >= MinimumDistance * MinimumDistance && DistanceSquared <= MaximumDistance * MaximumDistance ? EAbilityActivationResult::Success : EAbilityActivationResult::Failed;
    }

    void GA_WaterfowlDance::ActivateAbility(const FGameplayEventData*) {
        if (!CommitAbility() || !SetAnimationStateBool("WaterfowlDancing", true)) {
            CancelAbility();
            return;
        }

        ListenForGameplayEvent(TAG_Character_Event_WaterfowlDance_End, &GA_WaterfowlDance::OnDanceEnd);
        ListenForHitWindows(TAG_Character_Ability_Attack_WaterfowlDance);
        const AEnemyCharacter* Enemy = CoreUObject::Cast<AEnemyCharacter>(GetAvatarActor());
        const float Cooldown = Enemy != nullptr && Enemy->IsPatternTestMode() ? 0.0f : 25.0f;
        mReadyAt = GetAvatarActor()->GetWorld()->GetTimeSeconds() + Cooldown;
    }

    void GA_WaterfowlDance::OnDanceEnd(const FGameplayEventData&) {
        EndAbility();
    }

}
