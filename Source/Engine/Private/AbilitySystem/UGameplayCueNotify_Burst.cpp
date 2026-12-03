#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"

#include "Engine/AActor.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/UWorld.h"

namespace Engine {
    void UGameplayCueNotify_Burst::OnBurst(AActor& Target, const FGameplayCueParameters& Parameters) const {
        auto* World = Target.GetWorld();
        if (auto* Manager = World ? World->GetSubsystem<UGameplayCueManager>() : nullptr) {
            Manager->PlayBurst(BurstEffects, Target, Parameters);
        }
    }
}
