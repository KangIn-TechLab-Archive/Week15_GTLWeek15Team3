#include "Engine/AbilitySystem/UGameplayCueManager.h"

#include "Core/Log/Log.h"
#include "CoreUObject/FObjectRegistry.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/UWorld.h"

#include <algorithm>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogGameplayCue, Log, All);

        bool CanPlay(const UWorld* World) {
            return World && World->GetPlayState() != EWorldPlayState::Stopping &&
                World->GetPlayState() != EWorldPlayState::Stopped;
        }
    }

    void UGameplayCueManager::Initialize() {
        RegisterNativeGameplayCues(*this);
    }

    void UGameplayCueManager::RegisterBurst(const CoreUObject::UClass* BurstClass) {
        if (!BurstClass || !BurstClass->IsChildOf(UGameplayCueNotify_Burst::StaticClass()) || !BurstClass->CanCreate()) return;
        // Shared handlers are stateless. Their registry must outlive the cached UObjects.
        CoreUObject::FObjectRegistry::Get();
        static std::unordered_map<const CoreUObject::UClass*, std::unique_ptr<CoreUObject::UObject>> Defaults;
        auto& Entry = Defaults[BurstClass];
        if (!Entry) Entry = BurstClass->CreateInstance();
        const auto* Burst = static_cast<const UGameplayCueNotify_Burst*>(Entry.get());
        if (Burst && Burst->GameplayCueTag.IsValid()) mBursts.insert_or_assign(Burst->GameplayCueTag, Burst);
    }

    void UGameplayCueManager::RegisterLooping(const CoreUObject::UClass* LoopingActorClass) {
        if (!LoopingActorClass || !LoopingActorClass->IsChildOf(AGameplayCueNotify_Looping::StaticClass()) ||
            !LoopingActorClass->CanCreate()) return;
        auto Object = LoopingActorClass->CreateInstance();
        const auto* Loop = static_cast<const AGameplayCueNotify_Looping*>(Object.get());
        if (Loop && Loop->GameplayCueTag.IsValid()) mLoopClasses.insert_or_assign(Loop->GameplayCueTag, LoopingActorClass);
    }

    void UGameplayCueManager::HandleGameplayCue(AActor* Target, const FGameplayTag& CueTag, EGameplayCueEvent Event,
        const FGameplayCueParameters& Parameters) {
        auto* World = GetWorld();
        if (!World || !Target || Target->GetWorld() != World || !CueTag.IsValid()) return;
        UWorld::FDispatchScope Scope{World};
        const auto Matches = [&](const FLoop& Loop) {
            return Loop.Target == Target && Loop.Effect == Parameters.EffectHandle && Loop.Tag == CueTag;
        };
        // A pending-destroy target still owns loops that must be released.
        if (Event == EGameplayCueEvent::Removed) {
            const auto It = std::ranges::find_if(mLoops, Matches);
            if (It == mLoops.end()) return;
            const auto Ref = It->Actor;
            mLoops.erase(It);
            auto* Loop = CoreUObject::Cast<AGameplayCueNotify_Looping>(Ref.Get());
            if (Loop && !Loop->IsPendingDestroy()) {
                mDraining.push_back(Ref);
                Loop->OnRemoval(*Target, Parameters);
            }
            return;
        }
        if (!CanPlay(World) || Target->IsPendingDestroy()) return;
        for (auto Tag = CueTag; Tag.IsValid(); Tag = Tag.RequestDirectParent()) {
            if (auto It = mBursts.find(Tag); It != mBursts.end()) {
                if (Event == EGameplayCueEvent::Executed || Event == EGameplayCueEvent::OnActive) {
                    It->second->OnBurst(*Target, Parameters);
                }
                return;
            }
            if (auto It = mLoopClasses.find(Tag); It != mLoopClasses.end()) {
                if (Event == EGameplayCueEvent::Executed || std::ranges::any_of(mLoops, Matches)) return;
                auto* Loop = static_cast<AGameplayCueNotify_Looping*>(World->SpawnActor(It->second));
                if (!Loop) {
                    MACAW_LOG(LogGameplayCue, Warning, "Could not spawn looping cue '{}'.", CueTag.GetTagName().ToString());
                    return;
                }
                mLoops.push_back({Target, Parameters.EffectHandle, CueTag, Loop});
                Loop->OnApplication(*Target, Parameters);
                return;
            }
        }
        MACAW_LOG(LogGameplayCue, Verbose, "No handler for '{}'.", CueTag.GetTagName().ToString());
    }

    AActor* UGameplayCueManager::SpawnParticle(const FGameplayCueEffects& Effects, AActor* AttachTo, const FVector& Location, const FQuat& Rotation) {
        auto* World = GetWorld();
        if (!CanPlay(World) || Effects.ParticleTemplatePath.empty()) return nullptr;
        auto* Particle = static_cast<AParticleSystemActor*>(World->SpawnActor(AParticleSystemActor::StaticClass()));
        if (!Particle) return nullptr;
        // 로컬 공간 에미터는 첫 파티클을 만들기 전에 위치와 방향을 함께 적용
        Particle->SetActorTransform(FTransform{Location, Rotation, FVector{1.f, 1.f, 1.f}});
        auto* Component = Particle->GetParticleSystemComponent();
        if (Component && Effects.bAttachToTarget && AttachTo && AttachTo->GetRootComponent()) {
            Component->SetAttachParent(AttachTo->GetRootComponent());
        }
        // SetTemplatePath accepts paths even when the template failed to load.
        if (!Component || !Component->SetTemplatePath(Effects.ParticleTemplatePath) || !Component->GetTemplate()) {
            MACAW_LOG(LogGameplayCue, Warning, "Could not load cue particle '{}'.", Effects.ParticleTemplatePath);
            World->DestroyActor(CoreUObject::MakeObjectRef(Particle));
            return nullptr;
        }
        Component->ActivateSystem();
        return Particle;
    }

    AActor* UGameplayCueManager::PlayBurst(const FGameplayCueEffects& Effects, AActor& Target, const FGameplayCueParameters& Parameters) {
        auto* World = GetWorld();
        if (!CanPlay(World) || Target.GetWorld() != World || Target.IsPendingDestroy()) {
            return nullptr;
        }
        const FVector Location = Parameters.bHasLocation ? Parameters.Location : Target.GetActorLocation();
        auto* Particle = SpawnParticle(Effects, &Target, Location, Parameters.Rotation);
        if (Particle) {
            mBurstParticles.push_back(CoreUObject::MakeObjectRef(Particle));
        }
        if (auto* Audio = World->GetSubsystem<UAudioSubsystem>(); Audio && !Effects.SoundPath.empty()) {
            Audio->PlaySound(Effects.SoundPath, Effects.Volume, false);
        }
        return Particle;
    }

    void UGameplayCueManager::Tick(float) {
        auto* World = GetWorld();
        UWorld::FDispatchScope Scope{World};
        std::erase_if(mBurstParticles, [World](const auto& Ref) {
            auto* Actor = CoreUObject::Cast<AParticleSystemActor>(Ref.Get());
            if (!Actor || Actor->IsPendingDestroy()) return true;
            const auto* Component = Actor->GetParticleSystemComponent();
            if (Component && !Component->HasCompleted()) return false;
            World->DestroyActor(Ref);
            return true;
        });
        std::erase_if(mLoops, [World](const FLoop& Loop) {
            const auto* Actor = Loop.Actor.Get();
            if (!Actor || Actor->IsPendingDestroy()) return true;
            const auto* Target = Loop.Target.Get();
            if (Target && !Target->IsPendingDestroy() && Target->GetWorld() == World) return false;
            World->DestroyActor(Loop.Actor);
            return true;
        });
        std::erase_if(mDraining, [](const auto& Ref) { return !Ref.Get(); });
    }

    void UGameplayCueManager::ClearActiveCues() {
        auto* World = GetWorld();
        UWorld::FDispatchScope Scope{World};
        if (World) {
            for (const auto& Loop : mLoops) World->DestroyActor(Loop.Actor);
            for (const auto& Ref : mDraining) World->DestroyActor(Ref);
            for (const auto& Ref : mBurstParticles) World->DestroyActor(Ref);
        }
        mLoops.clear();
        mDraining.clear();
        mBurstParticles.clear();
    }

    void UGameplayCueManager::Deinitialize() {
        ClearActiveCues();
        mBursts.clear();
        mLoopClasses.clear();
    }
}
