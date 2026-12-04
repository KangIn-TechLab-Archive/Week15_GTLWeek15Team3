#pragma once

#include "Asset/AI/UBTTaskNode.h"
#include "Engine/AbilitySystem/FGameplayTag.h"
#include "UBTTask_ActivateAbility.generated.h"

namespace Engine {

    UCLASS()
    class UBTTask_ActivateAbility : public Asset::UBTTaskNode {
        GENERATED_BODY()

    public:
        void SetAbilityTag(const Engine::FGameplayTag& Tag) { mAbilityTag = Tag; }
        Asset::EBTNodeResult ExecuteTask(const Asset::FBTTaskContext& Context) const override;
        Asset::EBTNodeResult TickTask(const Asset::FBTTaskContext& Context, float ElapsedSeconds, float DeltaTime) const override;
        void AbortTask(const Asset::FBTTaskContext& Context) const override;

    private:
        Engine::FGameplayTag mAbilityTag{};
    };

}
