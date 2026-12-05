#include "Engine/AProjectGameModeBase.h"

#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/ALevelSequenceActor.h"
#include "Engine/APawn.h"
#include "Engine/APlayerController.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/UGameInstance.h"
#include "Engine/UWorld.h"

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogProjectGameMode, Log, All);
        constexpr auto TagEvent = EGameplayTagEventType::NewOrRemoved;
    }

    AProjectGameModeBase::AProjectGameModeBase() {
        SetDefaultPawnClassName("ATestCharacter");
        SetPlayerControllerClassName("APlayerController");
        SetHUDClassName("AGameHUD");
        SetRespectGameInstancePawnSelection(true);
    }

    const char* AProjectGameModeBase::GetPhaseName() const {
        switch (mPhase) {
        case EPhase::Title: return "Title";
        case EPhase::FieldIntro: return "FieldIntro";
        case EPhase::Field: return "Field";
        case EPhase::AwaitingEntry: return "AwaitingEntry";
        case EPhase::BossIntro: return "BossIntro";
        case EPhase::StartingCombat: return "StartingCombat";
        case EPhase::Combat: return "Combat";
        case EPhase::Defeated: return "Defeated";
        case EPhase::VictoryCinematic: return "VictoryCinematic";
        case EPhase::Cleared: return "Cleared";
        }
        return "";
    }

    void AProjectGameModeBase::SetPhase(EPhase Phase) {
        if (mPhase != Phase) {
            mPhase = Phase;
            MACAW_LOG(LogProjectGameMode, Log, "Phase: {}", GetPhaseName());
        }
    }

    void AProjectGameModeBase::SetGameplayInputLocked(bool Locked) {
        if (!Locked) {
            if (auto* Controller = mLockedController.Get()) {
                Controller->SetInputMode(mSavedInputMode);
            }
            mLockedController = {};
            return;
        }

        auto* Controller = GetWorld()->GetFirstPlayerController();
        if (Controller && mLockedController.Get() != Controller) {
            mSavedInputMode = Controller->GetInputMode();
            mLockedController = CoreUObject::MakeObjectRef(Controller);
            Controller->SetInputMode(EPlayerInputMode::UIOnly);
        }
    }

    void AProjectGameModeBase::DisconnectPlayer() {
        if (auto* ASC = mPlayerASC.Get()) {
            ASC->RegisterGameplayTagEvent(TAG_State_Dead, TagEvent).Remove(mPlayerDeath);
            ASC->RegisterGameplayTagEvent(TAG_Demo_State_Dead, TagEvent).Remove(mDemoDeath);
        }
        mPlayerASC = {};
        mPlayer = {};
        mPlayerDeath = {};
        mDemoDeath = {};
        mPlayerDied = false;
    }

    void AProjectGameModeBase::RefreshPlayerSubscription() {
        auto* Controller = GetWorld()->GetFirstPlayerController();
        auto* Player = Controller ? Controller->GetPawn() : nullptr;
        auto* ASC = UAbilitySystemComponent::Find(Player);
        if (mPlayer.Get() == Player && mPlayerASC.Get() == ASC) {
            return;
        }

        DisconnectPlayer();
        if (Player && ASC) {
            mPlayer = CoreUObject::MakeObjectRef(Player);
            mPlayerASC = CoreUObject::MakeObjectRef(ASC);
            const auto RecordDeath = [this](const FGameplayTag&, Int32 Count) {
                mPlayerDied |= Count > 0;
            };
            mPlayerDeath = ASC->RegisterGameplayTagEvent(TAG_State_Dead, TagEvent).Add(RecordDeath);
            mDemoDeath = ASC->RegisterGameplayTagEvent(TAG_Demo_State_Dead, TagEvent).Add(RecordDeath);
        }
    }

    bool AProjectGameModeBase::PlaySequence(const char* ActorName) {
        mSequenceFinished = false;
        auto* Actor = CoreUObject::Cast<ALevelSequenceActor>(GetWorld()->FindActor(ActorName));
        if (Actor && Actor->HasBegunPlay()) {
            auto& Player = Actor->GetPlayer();
            Player.SetLooping(false);
            Player.SetRestoreOnFinish(true);
            if (Player.Play()) {
                mSequence = CoreUObject::MakeObjectRef(Actor);
                MACAW_LOG(LogProjectGameMode, Log, "Sequence started: {}", ActorName);
                return true;
            }
        }
        MACAW_LOG(LogProjectGameMode, Warning, "Sequence unavailable: {}", ActorName);
        mSequenceFinished = true;
        return false;
    }

    void AProjectGameModeBase::UpdateSequence() {
        auto* Actor = mSequence.Get();
        if (!Actor) {
            if (mPhase == EPhase::FieldIntro || mPhase == EPhase::BossIntro || mPhase == EPhase::VictoryCinematic) {
                mSequenceFinished = true;
            }
            return;
        }

        auto& Player = Actor->GetPlayer();
        if (Player.GetState() != ESequencePlayState::Stopped) {
            return;
        }
        if (Player.HasReachedEnd()) {
            MACAW_LOG(LogProjectGameMode, Log, "Sequence finished: {}", Actor->GetName());
        } else {
            MACAW_LOG(LogProjectGameMode, Warning, "Sequence stopped early: {}", Actor->GetName());
        }
        mSequence = {};
        mSequenceFinished = true;
    }

    void AProjectGameModeBase::OnWorldUpdateFinished() {
        RefreshPlayerSubscription();
        auto* ASC = mPlayerASC.Get();
        const bool PlayerDead = mPlayerDied || (ASC && (ASC->HasMatchingGameplayTag(TAG_State_Dead) ||
            ASC->HasMatchingGameplayTag(TAG_Demo_State_Dead)));
        UpdateSequence();
        ResolveUpdate(PlayerDead);
        if (mPhase == EPhase::Defeated) {
            if (auto* Actor = mSequence.Get()) {
                Actor->GetPlayer().Stop();
                mSequence = {};
            }
            SetGameplayInputLocked(true);
        }
        mPlayerDied = false;
    }

    void AProjectGameModeBase::ResolveUpdate(bool) {}

    void AProjectGameModeBase::EndPlay() {
        DisconnectPlayer();
        if (auto* Actor = mSequence.Get()) {
            Actor->GetPlayer().Stop();
        }
        mSequence = {};
        SetGameplayInputLocked(false);
        AGameMode::EndPlay();
    }

    bool AFieldGameMode::NotifyNewGameReady() {
        if (mPhase == EPhase::Title) {
            auto* Controller = GetWorld()->GetFirstPlayerController();
            if (!Controller || !Controller->GetPawn()) {
                return false;
            }
            SetGameplayInputLocked(true);
            SetPhase(EPhase::FieldIntro);
            PlaySequence("FieldIntro");
        }
        return true;
    }

    void AFieldGameMode::ResolveUpdate(bool PlayerDead) {
        if (mPhase == EPhase::Title) {
            // Portal rollback recreates Field with the title already dismissed.
            Core::FString Phase;
            auto* Instance = GetGameInstance();
            if (Instance && Instance->TryGetSessionValue("TitleMenu.StartField", Phase) && Phase == "Playing") {
                SetPhase(EPhase::Field);
            }
        }
        if (PlayerDead && (mPhase == EPhase::Field || mPhase == EPhase::FieldIntro)) {
            SetPhase(EPhase::Defeated);
        } else if (mPhase == EPhase::FieldIntro && mSequenceFinished) {
            SetGameplayInputLocked(false);
            SetPhase(EPhase::Field);
        }
    }

    ABossArenaGameMode::ABossArenaGameMode() {
        mPhase = EPhase::AwaitingEntry;
    }

    AEnemyCharacter* ABossArenaGameMode::FindBoss() const {
        return CoreUObject::Cast<AEnemyCharacter>(GetWorld()->FindActor("Malenia"));
    }

    void ABossArenaGameMode::DisconnectBoss() {
        if (auto* ASC = mBossASC.Get()) {
            ASC->RegisterGameplayTagEvent(TAG_State_Dead, TagEvent).Remove(mBossDeath);
        }
        mBossASC = {};
        mBossDeath = {};
        mBossDied = false;
    }

    void ABossArenaGameMode::BindBoss(UAbilitySystemComponent* ASC) {
        if (mBossASC.Get() == ASC) {
            return;
        }
        DisconnectBoss();
        if (ASC) {
            mBossASC = CoreUObject::MakeObjectRef(ASC);
            mBossDeath = ASC->RegisterGameplayTagEvent(TAG_State_Dead, TagEvent).Add(
                [this](const FGameplayTag&, Int32 Count) { mBossDied |= Count > 0; });
        }
    }

    bool ABossArenaGameMode::NotifyArenaEntered() {
        if (mPhase == EPhase::AwaitingEntry) {
            if (!FindBoss()) {
                return false;
            }
            SetGameplayInputLocked(true);
            SetPhase(EPhase::BossIntro);
            PlaySequence("BossIntro");
        }
        return true;
    }

    void ABossArenaGameMode::ResolveUpdate(bool PlayerDead) {
        if (mPhase == EPhase::VictoryCinematic) {
            if (mSequenceFinished) {
                SetGameplayInputLocked(false);
                SetPhase(EPhase::Cleared);
            }
            return;
        }
        if (mPhase == EPhase::Defeated || mPhase == EPhase::Cleared) {
            return;
        }

        if (PlayerDead) {
            SetPhase(EPhase::Defeated);
            return;
        }

        if (mPhase == EPhase::BossIntro && mSequenceFinished) {
            SetPhase(EPhase::StartingCombat);
        }
        auto* Boss = FindBoss();
        if (mPhase == EPhase::StartingCombat && Boss) {
            BindBoss(UAbilitySystemComponent::Find(Boss));
            if (Boss->StartCombat()) {
                if (auto* Instance = GetGameInstance()) {
                    Instance->SetSessionValue("Ossuary.BossPhase", "Started");
                }
                SetGameplayInputLocked(false);
                SetPhase(EPhase::Combat);
            }
        }
        if (mPhase == EPhase::Combat) {
            auto* ASC = mBossASC.Get();
            if (mBossDied || (ASC && ASC->HasMatchingGameplayTag(TAG_State_Dead))) {
                SetGameplayInputLocked(true);
                SetPhase(EPhase::VictoryCinematic);
                PlaySequence("BossDefeat");
            }
        }
    }

    void ABossArenaGameMode::EndPlay() {
        DisconnectBoss();
        AProjectGameModeBase::EndPlay();
    }
}
