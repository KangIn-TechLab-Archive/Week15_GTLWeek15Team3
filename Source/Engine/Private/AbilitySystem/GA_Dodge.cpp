#include "Engine/AbilitySystem/GA_Dodge.h"

#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/ACharacter.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/UWorld.h"

#include <random>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogDodge, Log, All);
        constexpr float LowHealthFraction = 0.35f;
        constexpr float BurstDamageFraction = 0.20f;
        constexpr float BurstWindow = 1.25f;
        constexpr float DodgeCooldown = 4.0f;
    }

    GA_Dodge::GA_Dodge() {
        AbilityTags.AddTag(TAG_Character_Ability_Dodge);
        ActivationOwnedTags.AddTag(TAG_Character_State_Dodging);
        ActivationBlockedTags.AddTag(TAG_Character_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_Character_State_Dead);
        ActivationBlockedTags.AddTag(TAG_State_Dead);
        BlockAbilitiesWithTag.AddTag(TAG_Character_Ability_Attack);
    }

    void GA_Dodge::RecordDamage(float Damage) {
        const float Now = GetAvatarActor()->GetWorld()->GetTimeSeconds();
        while (!mRecentDamage.empty() && Now - mRecentDamage.front().Time > BurstWindow) {
            mRecentDamage.pop_front();
        }
        mRecentDamage.push_back({Now, Damage});
    }

    bool GA_Dodge::TryActivateForCombo(bool SideOnly) {
        mComboActivationRequested = true;
        mSideDodgeRequested = SideOnly;
        const EAbilityActivationResult Result = GetAbilitySystemComponent()->TryActivateAbility(GetSpecHandle());
        mComboActivationRequested = false;
        mSideDodgeRequested = false;
        return Result == EAbilityActivationResult::Success && IsActive();
    }

    EAbilityActivationResult GA_Dodge::CanActivateAbility() const {
        const EAbilityActivationResult BaseResult = UGameplayAbility::CanActivateAbility();
        if (BaseResult != EAbilityActivationResult::Success) {
            return BaseResult;
        }

        const Engine::ACharacter* Character = CoreUObject::Cast<Engine::ACharacter>(GetAvatarActor());
        if (Character == nullptr || Character->GetCharacterMovement() == nullptr || !Character->GetCharacterMovement()->IsMovingOnGround()) {
            return EAbilityActivationResult::Failed;
        }

        const float Now = Character->GetWorld()->GetTimeSeconds();
        if (Now < mReadyAt) {
            return EAbilityActivationResult::OnCooldown;
        }

        const Engine::UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
        if (!mComboActivationRequested && AbilitySystem->HasMatchingGameplayTag(TAG_Character_State_Attacking)) {
            return EAbilityActivationResult::TagsBlocked;
        }

        const float Health = AbilitySystem->GetNumericAttribute(UCharacterBaseAttributeSet::GetHealthAttribute());
        const float MaxHealth = AbilitySystem->GetNumericAttribute(UCharacterBaseAttributeSet::GetMaxHealthAttribute());
        if (Health <= 0.0f || MaxHealth <= 0.0f) {
            return EAbilityActivationResult::Failed;
        }

        if (mComboActivationRequested || Health <= MaxHealth * LowHealthFraction) {
            return EAbilityActivationResult::Success;
        }

        float RecentDamage = 0.0f;
        for (const FDamageSample& Sample : mRecentDamage) {
            if (Now - Sample.Time <= BurstWindow) {
                RecentDamage += Sample.Damage;
            }
        }
        return RecentDamage >= MaxHealth * BurstDamageFraction ? EAbilityActivationResult::Success : EAbilityActivationResult::Failed;
    }

    void GA_Dodge::ActivateAbility(const FGameplayEventData*) {
        if (!CommitAbility()) {
            CancelAbility();
            return;
        }

        static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
        std::discrete_distribution<Int32> DodgeChoices{4, 4, 1, 4, 4, 1, 1};
        std::uniform_int_distribution<Int32> Side{3, 4};
        const Int32 DodgeDirection = mSideDodgeRequested ? Side(Random) : DodgeChoices(Random);
        constexpr const char* DodgeNames[]{"Left", "Right", "QuickBackStep", "QuickStepLeft", "QuickStepRight", "LongBackstep", "MassiveLongBackstep"};
        ListenForGameplayEvent(TAG_Character_Event_Dodge_End, &GA_Dodge::OnDodgeEnd);
        if (GetAvatarActor()->GetName() == "Malenia") {
            ListenForGameplayEvent(TAG_Character_Event_Attack_CheckCombo, &GA_Dodge::OnDodgeEnd);
        }
        ListenForHitWindows(TAG_Character_Ability_Dodge);
        if (!SetAnimationStateInt("DodgeDirection", DodgeDirection) || !SetAnimationStateBool("Dodging", true)) {
            MACAW_LOG(LogDodge, Warning, "Dodge requires the Dodging and DodgeDirection animation variables.");
            CancelAbility();
            return;
        }

        mReadyAt = GetAvatarActor()->GetWorld()->GetTimeSeconds() + DodgeCooldown;
        mRecentDamage.clear();
        MACAW_LOG(LogDodge, Log, "Dodge started: direction={}, combo={}", DodgeNames[DodgeDirection], mComboActivationRequested);
    }

    void GA_Dodge::OnDodgeEnd(const FGameplayEventData&) {
        EndAbility();
    }
}
