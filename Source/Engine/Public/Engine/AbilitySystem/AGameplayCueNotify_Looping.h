#pragma once

#include "Engine/AActor.h"
#include "Engine/AbilitySystem/FGameplayCueTypes.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "AGameplayCueNotify_Looping.generated.h"

namespace Engine {
    UCLASS(Abstract)
    class AGameplayCueNotify_Looping : public AActor {
        GENERATED_BODY()
    public:
        FGameplayTag GameplayCueTag;
        FGameplayCueEffects ApplicationEffects, LoopingEffects, RemovalEffects;
        virtual void OnApplication(AActor& Target, const FGameplayCueParameters& Parameters);
        virtual void OnRemoval(AActor& Target, const FGameplayCueParameters& Parameters);
        bool InitializeDefaultComponents() override;
        void Tick(float DeltaTime) override;
        void EndPlay() override;

    private:
        void StopLoopSound();
        CoreUObject::TObjectRef<AActor> mLoopParticle;
        FSoundHandle mSound{};
        bool mRemoving{};
    };
}
