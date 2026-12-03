#ifdef _DEBUG

#include "Asset/FAssetManager.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/Examples/GE_Demo.h"
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "CoreUObject/FObjectDuplicationContext.h"
#include "Engine/FWorldCloner.h"
#include "Engine/FWorldContext.h"
#include "Engine/Particles/ParticleAssets.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include <cstdio>

#define REQUIRE(Expr) do { if (!(Expr)) { std::printf("[GAS] T8 FAIL %d: %s\n", __LINE__, #Expr); return false; } } while (false)

namespace Engine {
    bool RunGASLifetimeChecks() {
        Asset::FAssetManager Assets{"Templates/ThirdPerson/Content"};
        FWorldContext Editor{EWorldType::Editor};
        RegisterParticleAssetTypes(Assets);
        Editor.GetWorld()->SetAssets(&Assets);
        auto* Original = Editor.GetWorld()->SpawnActor(ATestCharacter::StaticClass());
        REQUIRE(Original && Original->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));

        FGameplayAbilitySpecHandle PreviousAbility;
        FActiveGameplayEffectHandle PreviousEffect;
        int Events = 0;
        for (int Pass = 0; Pass < 2; ++Pass) {
            Core::FString Error;
            CoreUObject::FObjectDuplicationContext Mapping;
            auto PIE = FWorldCloner::Clone(&Editor, EWorldType::PIE, &Mapping, Error);
            if (!PIE) std::printf("[GAS] Clone failed: %s\n", Error.c_str());
            REQUIRE(PIE);
            auto* World = PIE->GetWorld();
            REQUIRE(World->BeginPlay());
            UAbilitySystemComponent* ASC{};
            for (const auto& Actor : World->GetPersistentLevel()->GetActors()) {
                if (Actor->IsA<ATestCharacter>()) ASC = UAbilitySystemComponent::Find(Actor.get());
            }
            auto* Cues = World->GetSubsystem<UGameplayCueManager>();
            auto* Audio = World->GetSubsystem<UAudioSubsystem>();
            REQUIRE(ASC && Cues && Audio && Cues->GetActiveLoopCount() == 0);
            REQUIRE(ASC->GetAttributeSet<UDemoAttributeSet>()->GetHealth() == 100);
            REQUIRE(!ASC->HasMatchingGameplayTag(TAG_Demo_State_Stunned));
            REQUIRE(!ASC->RemoveActiveGameplayEffect(PreviousEffect));
            REQUIRE(ASC->TryActivateAbility(PreviousAbility) == EAbilityActivationResult::NotGranted);
            const auto* Slash = ASC->FindAbilitySpecByTag(TAG_Demo_Ability_Attack_Melee);
            REQUIRE(Slash);
            PreviousAbility = Slash->Handle;
            auto* Victim = World->SpawnActor(ATestCharacter::StaticClass());
            auto VictimRef = CoreUObject::MakeObjectRef(Victim);
            auto* Target = UAbilitySystemComponent::Find(Victim);
            REQUIRE(Target);
            const auto Stun = ASC->MakeOutgoingSpec(GE_Demo_Stun::StaticClass());
            REQUIRE(ASC->ApplyGameplayEffectSpecToTarget(Stun, Target).IsValid());
            REQUIRE(Cues->GetActiveLoopCount() == 1);
            bool Cleared{}, Rejected{};
            // Revoke the live skill during event broadcast, before its own listener runs.
            ASC->GetGameplayEventDelegate(TAG_Demo_Event_Attack_Hit).Add([&](const FGameplayEventData&) {
                ++Events;
                Cleared = ASC->ClearAbility(PreviousAbility);
                World->DestroyActor(Victim);
                Rejected = !ASC->ApplyGameplayEffectSpecToTarget(Stun, Target).IsValid();
            });
            REQUIRE(ASC->TryActivateAbility(PreviousAbility) == EAbilityActivationResult::Success);
            ASC->HandleAnimNotify("Demo.Event.Attack.Start");
            ASC->HandleAnimNotify("Demo.Event.Attack.Hit");
            REQUIRE(Events == Pass + 1 && Cleared && Rejected && !VictimRef.Get());
            REQUIRE(!ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking) && Cues->GetActiveLoopCount() == 0);
            REQUIRE(!ASC->FindAbilitySpecFromHandle(PreviousAbility));
            PreviousEffect = ASC->ApplyGameplayEffectSpecToSelf(Stun);
            REQUIRE(PreviousEffect.IsValid() && Cues->GetActiveLoopCount() == 1);
            World->EndPlay();
            REQUIRE(!ASC->IsPlaying() && Cues->GetActiveLoopCount() == 0 && Audio->GetActiveSoundCount() == 0);
        }
        std::puts("[GAS] T8 PASS 2 PIE clones; revoke/destroy in callback, pending target and stale handles rejected");
        return true;
    }
}
#endif
