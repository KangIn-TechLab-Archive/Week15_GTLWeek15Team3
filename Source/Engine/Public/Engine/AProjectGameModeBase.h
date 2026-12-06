#pragma once

#include <optional>

#include "CoreUObject/TDelegate.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AGameMode.h"
#include "Engine/EPlayerInputMode.h"
#include "AProjectGameModeBase.generated.h"

namespace Engine {
    class AEnemyCharacter;
    class ALevelSequenceActor;
    class UAbilitySystemComponent;

    UCLASS()
    class AProjectGameModeBase : public AGameMode {
        GENERATED_BODY()

    public:
        AProjectGameModeBase();
        void EndPlay() override;
        void OnWorldUpdateFinished() override;
        const char* GetPhaseName() const;
        APlayerStart* FindRespawnStart() const;

    protected:
        enum class EPhase { Title, FieldIntro, Field, AwaitingEntry, BossIntro, StartingCombat, Combat, Defeated, VictoryCinematic, Cleared };
        void SetPhase(EPhase Phase);
        bool PlaySequence(const char* ActorName);
        void SetGameplayInputLocked(bool Locked);
        virtual void ResolveUpdate(bool PlayerDead);

        EPhase mPhase{EPhase::Title};
        bool mSequenceFinished{};
        bool mSequencePlayedToEnd{};

    private:
        void RefreshPlayerSubscription();
        void DisconnectPlayer();
        void UpdateSequence();

        CoreUObject::TObjectRef<APawn> mPlayer;
        CoreUObject::TObjectRef<UAbilitySystemComponent> mPlayerASC;
        CoreUObject::FDelegateHandle mPlayerDeath{};
        CoreUObject::FDelegateHandle mDemoDeath{};
        CoreUObject::TObjectRef<ALevelSequenceActor> mSequence;
        CoreUObject::TObjectRef<APlayerController> mLockedController;
        EPlayerInputMode mSavedInputMode{EPlayerInputMode::GameOnly};
        bool mPlayerDied{};
    };

    UCLASS()
    class AFieldGameMode final : public AProjectGameModeBase {
        GENERATED_BODY()

    public:
        void InitGame(const Core::FString& IncomingPlayerStartTag) override;
        bool ShouldStartWithHammer() const { return mStartWithHammer; }
        bool NotifyNewGameReady();
        void CaptureBossDoorCamera();
        bool TryRespawnPlayer();

    protected:
        void ResolveUpdate(bool PlayerDead) override;

    private:
        void RestoreBossDoorCamera(const Core::FString& Snapshot);

        bool mStartWithHammer{true};
        std::optional<float> mRespawnTime;
    };

    UCLASS()
    class ABossArenaGameMode final : public AProjectGameModeBase {
        GENERATED_BODY()

    public:
        ABossArenaGameMode();
        void InitGame(const Core::FString& IncomingPlayerStartTag) override;
        bool NotifyArenaEntered();
        void EndPlay() override;

    protected:
        void ResolveUpdate(bool PlayerDead) override;

    private:
        AEnemyCharacter* FindBoss() const;
        void BindBoss(UAbilitySystemComponent* ASC);
        void DisconnectBoss();
        void ReturnToFieldAfterDefeat();

        CoreUObject::TObjectRef<UAbilitySystemComponent> mBossASC;
        CoreUObject::FDelegateHandle mBossDeath{};
        bool mBossDied{};
        bool mBossReturnAttempted{};
        float mBossReturnTime{};
    };
}
