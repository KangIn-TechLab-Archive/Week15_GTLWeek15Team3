#ifdef _DEBUG

#include "Asset/FAssetManager.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "Engine/AbilitySystem/Examples/GE_Demo.h"
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/FWorldContext.h"
#include "Engine/Particles/ParticleAssets.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include <chrono>
#include <cstdio>
#include <thread>

#define CUE_CHECK(Expr) do { if (!(Expr)) { std::printf("[GAS] Cue FAIL %d: %s\n", __LINE__, #Expr); return false; } } while (false)

namespace Engine {
    namespace {
        bool TickFrames(UWorld& World, int Frames) {
            while (Frames-- > 0) {
                if (!World.Tick(Core::FTime::FromBase(1.f / 64.f))) return false;
            }
            return true;
        }

        // Verify actual actors and simulated particles, not only manager bookkeeping.
        bool CheckCueActors(UWorld& World, int Particles, int Loops, const FVector& At = {}) {
            for (const auto& Actor : World.GetPersistentLevel()->GetActors()) {
                if (const auto* FX = CoreUObject::Cast<AParticleSystemActor>(Actor.get())) {
                    CUE_CHECK(FX->GetActorLocation().Equals(At));
                    CUE_CHECK(FX->GetParticleSystemComponent()->GetActiveParticleCount() > 0);
                    --Particles;
                } else if (Actor->IsA(AGameplayCueNotify_Looping::StaticClass())) {
                    CUE_CHECK(Actor->GetActorLocation().Equals(At));
                    --Loops;
                }
            }
            CUE_CHECK(Particles == 0 && Loops == 0);
            return true;
        }
    }

    bool RunGASCueChecks() {
        Asset::FAssetManager Assets{"Templates/ThirdPerson/Content"};
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        CUE_CHECK(World && RegisterParticleAssetTypes(Assets));
        World->SetAssets(&Assets);
        auto* Target = World->SpawnActor(AActor::StaticClass());
        CUE_CHECK(Target && Target->AddComponent(CoreUObject::NewObject<USceneComponent>()));
        CUE_CHECK(Target->SetActorLocation({3.f, 2.f, 1.f}));
        CUE_CHECK(Target->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));
        auto* ASC = UAbilitySystemComponent::Find(Target);
        CUE_CHECK(ASC && ASC->InitAttributeSet<UDemoAttributeSet>() && World->BeginPlay());
        auto* Manager = World->GetSubsystem<UGameplayCueManager>();
        auto* Audio = World->GetSubsystem<UAudioSubsystem>();
        CUE_CHECK(Manager && Audio);

        auto Damage = ASC->MakeOutgoingSpec(GE_Demo_Damage::StaticClass());
        Damage.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, 20);
        Damage.HitLocation = {3.2f, 2.1f, 1.3f};
        Damage.bHasHitLocation = true;
        ASC->ApplyGameplayEffectSpecToSelf(Damage);
        CUE_CHECK(ASC->GetAttributeSet<UDemoAttributeSet>()->GetHealth() == 80);
        CUE_CHECK(Manager->GetBurstParticleCount() == 1 && Audio->GetActiveSoundCount() == 1);
        CUE_CHECK(TickFrames(*World, 3) && CheckCueActors(*World, 1, 0, Damage.HitLocation));
        CUE_CHECK(TickFrames(*World, 64) && Manager->GetBurstParticleCount() == 0);
        CUE_CHECK(CheckCueActors(*World, 0, 0));
        // MCI runs on wall time. Give the 0.46 s one-shot time to finish naturally.
        const auto Deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (Audio->GetActiveSoundCount() && std::chrono::steady_clock::now() < Deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            CUE_CHECK(TickFrames(*World, 1));
        }
        CUE_CHECK(Audio->GetActiveSoundCount() == 0);
        std::puts("[GAS] Burst PASS HP=80 FX at hit location, particles>0, sound=1, cleanup=0");

        const auto Stun = ASC->MakeOutgoingSpec(GE_Demo_Stun::StaticClass());
        const auto First = ASC->ApplyGameplayEffectSpecToSelf(Stun);
        const auto Second = ASC->ApplyGameplayEffectSpecToSelf(Stun);
        CUE_CHECK(First.IsValid() && Second.IsValid() && First != Second);
        CUE_CHECK(Manager->GetActiveLoopCount() == 2 && ASC->GetTagCount(TAG_Demo_State_Stunned) == 2);
        CUE_CHECK(TickFrames(*World, 4) && CheckCueActors(*World, 2, 2, Target->GetActorLocation()));
        CUE_CHECK(Target->SetActorLocation({5.f, -1.f, 1.f}));
        CUE_CHECK(TickFrames(*World, 4) && CheckCueActors(*World, 2, 2, Target->GetActorLocation()));
        CUE_CHECK(ASC->RemoveActiveGameplayEffect(First));
        CUE_CHECK(Manager->GetActiveLoopCount() == 1 && ASC->GetTagCount(TAG_Demo_State_Stunned) == 1);
        CUE_CHECK(TickFrames(*World, 24) && CheckCueActors(*World, 1, 1, Target->GetActorLocation()));
        CUE_CHECK(TickFrames(*World, 64) && Manager->GetActiveLoopCount() == 0);
        CUE_CHECK(ASC->GetTagCount(TAG_Demo_State_Stunned) == 0 && CheckCueActors(*World, 0, 0));
        CUE_CHECK(Audio->GetActiveSoundCount() == 0);
        World->EndPlay();
        std::puts("[GAS] T9 Loop PASS followed target, removed first, expired second, FX=2->1->0");
        return true;
    }
}

#endif
