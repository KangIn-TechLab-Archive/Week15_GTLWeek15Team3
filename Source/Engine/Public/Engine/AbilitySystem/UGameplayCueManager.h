#pragma once

#include "Engine/AbilitySystem/FGameplayCueTypes.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "UGameplayCueManager.generated.h"

namespace Engine {
    class UGameplayCueNotify_Burst;

    UCLASS()
    class UGameplayCueManager : public UWorldSubsystem {
        GENERATED_BODY()
    public:
        void Initialize() override;
        void Tick(float DeltaTime) override;
        void Deinitialize() override;
        void ClearActiveCues();
        void RegisterBurst(const CoreUObject::UClass* BurstClass);
        void RegisterLooping(const CoreUObject::UClass* LoopingActorClass);
        void HandleGameplayCue(AActor* Target, const FGameplayTag& CueTag, EGameplayCueEvent Event,
            const FGameplayCueParameters& Parameters);
        AActor* SpawnParticle(const FGameplayCueEffects& Effects, AActor* AttachTo, const FVector& Location);
        void PlayBurst(const FGameplayCueEffects& Effects, AActor& Target, const FGameplayCueParameters& Parameters);
        std::size_t GetActiveLoopCount() const { return mLoops.size(); }
        std::size_t GetBurstParticleCount() const { return mBurstParticles.size(); }

    private:
        struct FLoop {
            CoreUObject::TObjectRef<AActor> Target;
            FActiveGameplayEffectHandle Effect;
            FGameplayTag Tag;
            CoreUObject::TObjectRef<AActor> Actor;
        };
        std::unordered_map<FGameplayTag, const UGameplayCueNotify_Burst*> mBursts;
        std::unordered_map<FGameplayTag, const CoreUObject::UClass*> mLoopClasses;
        Core::TArray<FLoop> mLoops;
        Core::TArray<CoreUObject::TObjectRef<AActor>> mDraining;
        Core::TArray<CoreUObject::TObjectRef<AActor>> mBurstParticles;
    };

    void RegisterNativeGameplayCues(UGameplayCueManager& Manager);
}
