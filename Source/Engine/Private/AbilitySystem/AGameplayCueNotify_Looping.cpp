#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"

#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/UWorld.h"

namespace Engine {
    namespace {
        UParticleSystemComponent* GetParticle(AActor* Actor) {
            auto* Particle = CoreUObject::Cast<AParticleSystemActor>(Actor);
            return Particle && !Particle->IsPendingDestroy() ? Particle->GetParticleSystemComponent() : nullptr;
        }
    }

    bool AGameplayCueNotify_Looping::InitializeDefaultComponents() {
        return AddComponent(CoreUObject::NewObject<USceneComponent>());
    }

    void AGameplayCueNotify_Looping::OnApplication(AActor& Target, const FGameplayCueParameters& Parameters) {
        auto* World = GetWorld();
        if (!World || mRemoving) return;
        GetPrimaryActorTick().SetTickEnabled(false);
        const FVector Location = Parameters.bHasLocation ? Parameters.Location : Target.GetActorLocation();
        SetActorLocation(Location);
        if (GetRootComponent() && Target.GetRootComponent()) GetRootComponent()->SetAttachParent(Target.GetRootComponent());
        if (auto* Manager = World->GetSubsystem<UGameplayCueManager>()) {
            Manager->PlayBurst(ApplicationEffects, Target, Parameters);
            mLoopParticle = CoreUObject::MakeObjectRef(Manager->SpawnParticle(LoopingEffects, &Target, Location));
        }
        if (auto* Audio = World->GetSubsystem<UAudioSubsystem>(); Audio && !LoopingEffects.SoundPath.empty()) {
            const auto Handle = Audio->PlaySound(LoopingEffects.SoundPath, LoopingEffects.Volume, LoopingEffects.bLoopSound);
            if (LoopingEffects.bLoopSound) mSound = Handle;
        }
    }

    void AGameplayCueNotify_Looping::StopLoopSound() {
        if (!mSound.IsValid()) return;
        if (GetWorld()) {
            if (auto* Audio = GetWorld()->GetSubsystem<UAudioSubsystem>()) Audio->StopSound(mSound);
        }
        mSound = {};
    }

    void AGameplayCueNotify_Looping::OnRemoval(AActor& Target, const FGameplayCueParameters& Parameters) {
        if (mRemoving) return;
        mRemoving = true;
        StopLoopSound();
        if (auto* Particle = GetParticle(mLoopParticle.Get())) Particle->DeactivateSystem();
        if (auto* Manager = GetWorld()->GetSubsystem<UGameplayCueManager>()) {
            Manager->PlayBurst(RemovalEffects, Target, Parameters);
        }
        GetPrimaryActorTick().SetTickEnabled(true);
    }

    void AGameplayCueNotify_Looping::Tick(float) {
        if (!mRemoving) return;
        const auto* Particle = GetParticle(mLoopParticle.Get());
        if (!Particle || Particle->HasCompleted()) GetWorld()->DestroyActor(CoreUObject::MakeObjectRef(this));
    }

    void AGameplayCueNotify_Looping::EndPlay() {
        // Also covers forced destruction and a world stopped before the last particle expired.
        StopLoopSound();
        if (GetWorld() && mLoopParticle.Get()) GetWorld()->DestroyActor(mLoopParticle);
        mLoopParticle = {};
        AActor::EndPlay();
    }
}
