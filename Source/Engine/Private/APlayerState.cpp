#include "Engine/APlayerState.h"
#include "Engine/APawn.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "CoreUObject/Reflection/Cast.h"

namespace Engine {
    bool APlayerState::InitializeDefaultComponents() {
        if (!GetAbilitySystemComponent() && !AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>())) return false;
        GetAbilitySystemComponent()->SetAvatarActor(nullptr);
        return true;
    }

    UAbilitySystemComponent* APlayerState::GetAbilitySystemComponent() const {
        return GetComponentByClass<UAbilitySystemComponent>();
    }

    void APlayerState::BeginPlay() {
        AActor::BeginPlay();
        auto* Pawn = CoreUObject::Cast<APawn>(GetAbilitySystemComponent()->GetAvatarActor());
        if (Pawn && Pawn->HasBegunPlay()) Pawn->OnPlayerStateReady();
    }
}
