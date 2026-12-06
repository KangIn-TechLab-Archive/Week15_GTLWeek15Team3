#include "Engine/AbilitySystem/HunterSound.h"

#include "Asset/Animation/UAnimSequence.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Engine/AActor.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/UWorld.h"
#include "Engine/Component/USkeletalMeshComponent.h"

#include <memory>

namespace Engine {
    namespace {
        DEFINE_GAMEPLAY_TAG(SoundEvent, "Event.Hunter.Sound");
        DEFINE_GAMEPLAY_TAG(SoundCue, "GameplayCue.Hunter.Sound");
    }

    void UAnimNotify_HunterSound::Play(USkeletalMeshComponent& Mesh, const Core::FString& SoundAsset, float Volume) const {
        FGameplayEventData Event;
        Event.SoundAsset = SoundAsset;
        Event.SoundVolume = Volume;
        SendGameplayEventToActor(Mesh.GetOwner(), SoundEvent, Event);
    }

    GA_HunterSound::GA_HunterSound() {
        AbilityTriggers.push_back(SoundEvent);
    }

    void GA_HunterSound::ActivateAbility(const FGameplayEventData* TriggerEventData) {
        if (TriggerEventData && !TriggerEventData->SoundAsset.empty()) {
            FGameplayCueParameters Parameters;
            Parameters.SoundAsset = TriggerEventData->SoundAsset;
            Parameters.SoundVolume = TriggerEventData->SoundVolume;
            if (const AActor* Avatar = GetAvatarActor()) {
                Parameters.Location = Avatar->GetActorLocation();
                Parameters.bHasLocation = true;
            }
            GetAbilitySystemComponent()->ExecuteGameplayCue(SoundCue, Parameters);
        }
        EndAbility();
    }

    GC_HunterSound::GC_HunterSound() {
        GameplayCueTag = SoundCue;
    }

    void GC_HunterSound::OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const {
        if (Parameters.SoundAsset.empty()) return;
        UWorld* World = Target.GetWorld();
        if (UGameplayCueManager* Manager = World ? World->GetSubsystem<UGameplayCueManager>() : nullptr) {
            FGameplayCueEffects Effects;
            Effects.SoundPath = Parameters.SoundAsset;
            Effects.Volume = Parameters.SoundVolume;
            Manager->PlayBurst(Effects, Target, Parameters);
        }
    }

    namespace HunterSound {
        bool Dispatch(USkeletalMeshComponent& Mesh, const Asset::FAnimNotifyEvent& Key) {
            if (Key.mNotifyClass.empty() || Key.mDuration != 0.0) return false;
            const CoreUObject::UClass* Class = CoreUObject::FReflectionRegistry::FindClass(Key.mNotifyClass);
            if (!Class || !Class->IsChildOf(UAnimNotify::StaticClass()) || !Class->CanCreate()) return true;
            std::unique_ptr<CoreUObject::UObject> Object = Class->CreateInstance();
            if (const auto* Notify = CoreUObject::Cast<UAnimNotify>(Object.get())) Notify->Notify(Mesh, Key);
            return true;
        }
    }
}
