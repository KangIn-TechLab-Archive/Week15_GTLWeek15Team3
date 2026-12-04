#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"

namespace Engine {
    void UAbilitySystemComponent::ExecuteGameplayCue(const FGameplayTag& Tag, const FGameplayCueParameters& Params) {
        if (!IsPlaying() || !GetAvatarActor() || !Tag.IsValid()) return;
        UWorld::FDispatchScope Scope{GetWorld()};
        if (auto* Manager = GetWorld()->GetSubsystem<UGameplayCueManager>()) {
            Manager->HandleGameplayCue(GetAvatarActor(), Tag, EGameplayCueEvent::Executed, Params);
        }
    }

    void UAbilitySystemComponent::InvokeGameplayCues(const FGameplayEffectSpec& Spec,
        FActiveGameplayEffectHandle Handle, EGameplayCueEvent Event) {
        if (Spec.Def->GameplayCues.empty() || !GetWorld() || !GetAvatarActor()) return;
        auto* Manager = GetWorld()->GetSubsystem<UGameplayCueManager>();
        if (!Manager) return;

        FGameplayCueParameters Params;
        Params.EffectHandle = Handle;
        Params.Instigator = Spec.Instigator;
        Params.EffectCauser = Spec.EffectCauser;
        Params.Location = Spec.bHasHitLocation ? Spec.HitLocation : GetAvatarActor()->GetActorLocation();
        Params.bHasLocation = true;
        if (!Spec.Def->Modifiers.empty()) {
            Spec.Def->Modifiers.front().ModifierMagnitude.Evaluate(Spec, Params.RawMagnitude);
        }
        for (const auto& Tag : Spec.Def->GameplayCues) {
            if (Event != EGameplayCueEvent::Removed && !IsPlaying()) break;
            if ((Event == EGameplayCueEvent::OnActive || Event == EGameplayCueEvent::WhileActive)
                && !FindActiveEffect(Handle)) break;
            Manager->HandleGameplayCue(GetAvatarActor(), Tag, Event, Params);
        }
    }
}
