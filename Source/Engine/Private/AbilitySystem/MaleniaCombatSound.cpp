#include "Engine/AbilitySystem/MaleniaCombatSound.h"

#include "Engine/AActor.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/UWorld.h"
#include "Engine/Component/USkeletalMeshComponent.h"

#include <string>

namespace Engine {
    void UAnimNotify_MaleniaCombatSound::Play(USkeletalMeshComponent& Mesh, const Core::FString& SoundAsset, float Volume) const {
        FGameplayEventData Event;
        Event.SoundAsset = SoundAsset;
        Event.SoundVolume = Volume;
        SendGameplayEventToActor(Mesh.GetOwner(), TAG_Character_Event_Malenia_CombatSound, Event);
    }

    GA_MaleniaCombatSound::GA_MaleniaCombatSound() {
        AbilityTriggers.push_back(TAG_Character_Event_Malenia_CombatSound);
    }

    void GA_MaleniaCombatSound::ActivateAbility(const FGameplayEventData* TriggerEventData) {
        if (TriggerEventData != nullptr && (TriggerEventData->Variant > 0 || !TriggerEventData->SoundAsset.empty())) {
            FGameplayCueParameters Parameters;
            Parameters.Variant = TriggerEventData->Variant;
            Parameters.SoundAsset = TriggerEventData->SoundAsset;
            Parameters.SoundVolume = TriggerEventData->SoundVolume;
            GetAbilitySystemComponent()->ExecuteGameplayCue(TAG_GameplayCue_Malenia_CombatSound, Parameters);
        }
        EndAbility();
    }

    GC_MaleniaCombatSound::GC_MaleniaCombatSound() {
        GameplayCueTag = TAG_GameplayCue_Malenia_CombatSound;
    }

    void GC_MaleniaCombatSound::OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const {
        if (Parameters.Variant <= 0 && Parameters.SoundAsset.empty()) {
            return;
        }

        if (UGameplayCueManager* Manager = Target.GetWorld()->GetSubsystem<UGameplayCueManager>()) {
            FGameplayCueEffects Effects;
            Effects.SoundPath = Parameters.SoundAsset.empty() ? "Audio/Malenia/Combat/" + std::to_string(Parameters.Variant) + ".masset" : Parameters.SoundAsset;
            Effects.Volume = Parameters.SoundVolume;
            Manager->PlayBurst(Effects, Target, Parameters);
        }
    }
}
