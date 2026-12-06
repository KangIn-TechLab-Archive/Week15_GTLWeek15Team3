#include "Engine/AbilitySystem/GA_WaterfowlDance.h"

#include "Engine/AActor.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/USphereComponent.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/UWorld.h"
#include "CoreUObject/Reflection/Cast.h"

namespace Engine {

    namespace {
        void PlayWaterfowlBurst(const AActor& Owner, const Core::FString& HitComponentName, float RadiusScale) {
            const USphereComponent* Hit = nullptr;
            UParticleSystemComponent* Burst = nullptr;
            for (const std::unique_ptr<UActorComponent>& Component : Owner.GetComponents()) {
                if (Component->GetName() == HitComponentName) {
                    Hit = CoreUObject::Cast<USphereComponent>(Component.get());
                } else if (Component->GetName() == "WaterfowlFinishBurst") {
                    Burst = CoreUObject::Cast<UParticleSystemComponent>(Component.get());
                }
            }

            if (Hit != nullptr && Burst != nullptr) {
                const float Radius = Hit->GetScaledSphereRadius().GetBase() * RadiusScale;
                Burst->SetTransform(FTransform{Hit->GetTransform().mLocation, FQuat{}, {Radius, Radius, Radius}});
                Burst->ActivateSystem(true);
            }
        }

        bool UpdateWaterfowlTrail(UParticleSystemComponent& Trail, const USkeletalMeshComponent& Mesh) {
            FTransform BladeTransform;
            if (!Mesh.GetBoneWorldTransform(Mesh.GetBoneIndex("R_Blade"), BladeTransform)) {
                return false;
            }

            constexpr float BladeCenterOffset = 1.36f;
            FTransform Transform = Trail.GetTransform();
            Transform.mLocation = BladeTransform.mLocation + BladeTransform.mRotation.UpVector() * BladeCenterOffset;
            Transform.mRotation = BladeTransform.mRotation;
            Trail.SetTransform(Transform);
            return true;
        }
    }

    void UAnimNotifyState_WaterfowlTrail::NotifyBegin(USkeletalMeshComponent& Mesh, const Core::FString&, double) {
        AActor* Owner = Mesh.GetOwner();
        if (Owner == nullptr) return;

        PlayWaterfowlBurst(*Owner, "WaterfowlFinishOverlap", 0.9f);
        for (const std::unique_ptr<UActorComponent>& Component : Owner->GetComponents()) {
            if (Component->GetName() != "WaterfowlTrail") continue;
            UParticleSystemComponent* Trail = CoreUObject::Cast<UParticleSystemComponent>(Component.get());
            if (Trail != nullptr && UpdateWaterfowlTrail(*Trail, Mesh)) {
                mTrail = CoreUObject::MakeObjectRef(Trail);
                Trail->ActivateSystem(true);
            }
            break;
        }
    }

    void UAnimNotifyState_WaterfowlTrail::NotifyTick(USkeletalMeshComponent& Mesh, const Core::FString&, float) {
        if (UParticleSystemComponent* Trail = mTrail.Get()) UpdateWaterfowlTrail(*Trail, Mesh);
    }

    void UAnimNotifyState_WaterfowlTrail::NotifyEnd(USkeletalMeshComponent&, const Core::FString&) {
        if (UParticleSystemComponent* Trail = mTrail.Get()) Trail->DeactivateSystem();
        mTrail.Reset();
    }

    void UAnimNotifyState_WaterfowlFinish::NotifyBegin(USkeletalMeshComponent& Mesh, const Core::FString& Name, double Duration) {
        AActor* Owner = Mesh.GetOwner();
        if (Owner == nullptr) return;

        PlayWaterfowlBurst(*Owner, mHitComponentName, 1.0f);

        UAnimNotifyState_MeleeHit::NotifyBegin(Mesh, Name, Duration);
    }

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

        const UAbilitySystemComponent& AbilitySystem = *GetAbilitySystemComponent();
        const float MaxHealth = AbilitySystem.GetNumericAttribute(UCharacterBaseAttributeSet::GetMaxHealthAttribute());
        const float Health = AbilitySystem.GetNumericAttribute(UCharacterBaseAttributeSet::GetHealthAttribute());
        if (MaxHealth <= 0.0f || Health <= 0.0f || Health > MaxHealth * 0.75f) {
            return EAbilityActivationResult::Failed;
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
