#include "Engine/AProjectGameModeBase.h"

#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/ALevelSequenceActor.h"
#include "Engine/ACharacter.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/APawn.h"
#include "Engine/APlayerController.h"
#include "Engine/APlayerStart.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/Component/USpringArmComponent.h"
#include "Engine/FProject.h"
#include "Engine/FWorldContext.h"
#include "Engine/UGameInstance.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"

#include <format>
#include <locale>
#include <sstream>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogProjectGameMode, Log, All);
        constexpr auto TagEvent = EGameplayTagEventType::NewOrRemoved;
        constexpr auto FieldStartStateKey = "TitleMenu.StartField";
        constexpr auto BossIntroSeenKey = "Ossuary.BossIntroSeen";
        constexpr auto BossReturnKey = "Ossuary.BossReturnPending";
        constexpr auto BossDoorCameraKey = "Ossuary.BossDoorCamera";
        constexpr auto BossDoorRespawnTag = "BossDoorRespawn";
        constexpr float DefeatDisplaySeconds = 4.0f;

        bool SessionFlag(const UGameInstance* Instance, const char* Key) {
            Core::FString Value;
            return Instance && Instance->TryGetSessionValue(Key, Value) && Value == "1";
        }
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

    APlayerStart* AProjectGameModeBase::FindRespawnStart() const {
        UWorld* World{GetWorld()};
        const auto* Settings = World ? World->GetWorldSettings() : nullptr;
        const auto* Level = World ? World->GetPersistentLevel() : nullptr;
        if (!Settings || !Level || Settings->GetRespawnStartTag().empty()) {
            return nullptr;
        }

        APlayerStart* Match{};
        for (const auto& Actor : Level->GetActors()) {
            auto* Start = CoreUObject::Cast<APlayerStart>(Actor.get());
            if (Start && !Start->IsPendingDestroy() && Start->GetPlayerStartTag() == Settings->GetRespawnStartTag()) {
                if (Match) {
                    return nullptr;
                }
                Match = Start;
            }
        }
        return Match;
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
        mSequencePlayedToEnd = false;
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
        mSequencePlayedToEnd = Player.HasReachedEnd();
        if (mSequencePlayedToEnd) {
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

    void AFieldGameMode::InitGame(const Core::FString& IncomingPlayerStartTag) {
        // 새 헌터의 장착이 시작되기 전에 실제 스폰 지점으로 필드 입구와 보스 재도전 구분
        const auto* Start = ChoosePlayerStart(IncomingPlayerStartTag);
        mStartWithHammer = !Start || Start->GetPlayerStartTag() != BossDoorRespawnTag;
        const auto* Settings = GetWorld()->GetWorldSettings();
        if (Start && Settings && !IncomingPlayerStartTag.empty() &&
            IncomingPlayerStartTag == Settings->GetRespawnStartTag() && Start->GetPlayerStartTag() == IncomingPlayerStartTag) {
            // 사망 재도전은 입구 태그를 명시. 목적지의 새 세션을 시작 상태로 기록해 타이틀과 인트로 생략
            if (auto* Instance = GetGameInstance()) {
                Instance->SetSessionValue(FieldStartStateKey, "Playing");
            }
            SetPhase(EPhase::Field);
        }
        AProjectGameModeBase::InitGame(IncomingPlayerStartTag);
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

    void AFieldGameMode::CaptureBossDoorCamera() {
        auto* Instance = GetGameInstance();
        if (!Instance) {
            return;
        }
        Instance->RemoveSessionValue(BossDoorCameraKey);

        auto* Controller = GetWorld()->GetFirstPlayerController();
        auto* Character = Controller ? Controller->GetCharacter() : nullptr;
        auto* Boom = Character ? Character->GetCameraBoom() : nullptr;
        if (Boom) {
            const auto& Rotation = Controller->ShouldUseMouseLook()
                ? Controller->GetControlRotation()
                : Boom->GetControlRotation();
            Instance->SetSessionValue(BossDoorCameraKey,
                std::format("{} {} {}", Rotation.pitch, Rotation.yaw, Rotation.roll));
        }
    }

    void AFieldGameMode::RestoreBossDoorCamera(const Core::FString& Snapshot) {
        auto* World = GetWorld();
        auto* Controller = World->GetFirstPlayerController();
        auto* Character = Controller ? Controller->GetCharacter() : nullptr;
        auto* Boom = Character ? Character->GetCameraBoom() : nullptr;
        if (!Boom) {
            return;
        }

        FRotator Rotation{};
        std::istringstream Input{Snapshot};
        Input.imbue(std::locale::classic());
        if (!(Input >> Rotation.pitch >> Rotation.yaw >> Rotation.roll)) {
            return;
        }

        // 포탈을 향한 좌우 방향을 복원하고 상하 각도와 롤은 새 야도 카메라의 기본값 사용
        Rotation.pitch = Boom->GetControlRotation().pitch;
        Rotation.roll = Boom->GetControlRotation().roll;
        if (!Boom->SetControlRotation(Rotation)) {
            return;
        }
        Controller->SetControlRotation(Rotation);
        Boom->UpdateDesiredArmLocation(0.0f);
        if (auto* Camera = Character->GetFollowCamera()) {
            World->SetActiveCamera(Camera);
        }
        if (auto* Manager = World->GetPlayerCameraManager()) {
            Manager->UpdateCamera({});
        }
    }

    bool AFieldGameMode::TryRespawnPlayer() {
        if (mPhase != EPhase::Defeated) {
            return false;
        }

        auto* World = GetWorld();
        const auto* Project = World->GetProject();
        const auto* Start = FindRespawnStart();
        if (!Project || !Start) {
            return false;
        }

        // 새 월드의 권속 풀·포탈·타이머를 기본값에서 시작. 로딩 실패 시 기존 패배 월드를 보존하는 새 판 전환 사용
        FLevelTransitionRequest Request{};
        Request.mMode = ELevelTransitionMode::LoadingScreen;
        Request.mTargetScenePath = Project->GetNewRunScene();
        Request.mLoadingWidgetAssetPath = "UI/LoadingScreen.masset";
        Request.mTargetPlayerStartTag = Start->GetPlayerStartTag();
        Request.mStartNewRun = true;
        if (!World->RequestLevelTransitionWithConfig(Request)) {
            return false;
        }

        mRespawnTime.reset();
        return true;
    }

    void AFieldGameMode::ResolveUpdate(bool PlayerDead) {
        if (mPhase == EPhase::Defeated) {
            if (mRespawnTime && GetWorld()->GetTimeSeconds() >= *mRespawnTime && !TryRespawnPlayer()) {
                mRespawnTime.reset();
                MACAW_LOG(LogProjectGameMode, Warning, "Could not request a new run from the configured Field PlayerStart");
            }
            return;
        }

        if (mPhase == EPhase::Title) {
            // Portal rollback recreates Field with the title already dismissed.
            Core::FString Phase;
            auto* Instance = GetGameInstance();
            if (Instance && Instance->TryGetSessionValue(FieldStartStateKey, Phase) && Phase == "Playing") {
                // The destination scripts have read the return flag while initializing the portal.
                Core::FString CameraSnapshot;
                if (SessionFlag(Instance, BossReturnKey) && Instance->TryGetSessionValue(BossDoorCameraKey, CameraSnapshot)) {
                    RestoreBossDoorCamera(CameraSnapshot);
                }
                Instance->RemoveSessionValue(BossDoorCameraKey);
                Instance->RemoveSessionValue(BossReturnKey);
                SetPhase(EPhase::Field);
            }
        }
        if (PlayerDead && (mPhase == EPhase::Field || mPhase == EPhase::FieldIntro)) {
            SetPhase(EPhase::Defeated);
            mRespawnTime = GetWorld()->GetTimeSeconds() + DefeatDisplaySeconds;
        } else if (mPhase == EPhase::FieldIntro && mSequenceFinished) {
            SetGameplayInputLocked(false);
            SetPhase(EPhase::Field);
        }
    }

    ABossArenaGameMode::ABossArenaGameMode() {
        mPhase = EPhase::AwaitingEntry;
    }

    void ABossArenaGameMode::InitGame(const Core::FString& IncomingPlayerStartTag) {
        AProjectGameModeBase::InitGame(IncomingPlayerStartTag);

        auto* Instance = GetGameInstance();
        if (SessionFlag(Instance, BossReturnKey) && !Instance->GetLastLevelTransitionError().empty()) {
            // The loader can recreate BossArena if returning to Field failed.
            Instance->RemoveSessionValue(BossReturnKey);
            mBossReturnAttempted = true;
            SetPhase(EPhase::Defeated);
            SetGameplayInputLocked(true);
        }
    }

    void ABossArenaGameMode::ReturnToFieldAfterDefeat() {
        mBossReturnAttempted = true;
        auto* Instance = GetGameInstance();
        if (!Instance) {
            return;
        }

        FLevelTransitionRequest Request{};
        Request.mMode = ELevelTransitionMode::LoadingScreen;
        Request.mTargetScenePath = "Maps/Field.masset";
        Request.mLoadingWidgetAssetPath = "UI/LoadingScreen.masset";
        Request.mTargetPlayerStartTag = BossDoorRespawnTag;
        if (!GetWorld()->RequestLevelTransitionWithConfig(Request)) {
            MACAW_LOG(LogProjectGameMode, Warning, "Could not request return to the Field boss door");
            return;
        }

        Instance->SetSessionValue(FieldStartStateKey, "Playing");
        Instance->SetSessionValue(BossReturnKey, "1");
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
            if (SessionFlag(GetGameInstance(), BossIntroSeenKey)) {
                SetPhase(EPhase::StartingCombat);
            } else {
                SetPhase(EPhase::BossIntro);
                PlaySequence("BossIntro");
            }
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
        if (mPhase == EPhase::Defeated) {
            if (!mBossReturnAttempted && GetWorld()->GetTimeSeconds() >= mBossReturnTime) {
                ReturnToFieldAfterDefeat();
            }
            return;
        }
        if (mPhase == EPhase::Cleared) {
            return;
        }

        if (mPhase == EPhase::BossIntro && mSequenceFinished) {
            if (mSequencePlayedToEnd) {
                if (auto* Instance = GetGameInstance()) {
                    Instance->SetSessionValue(BossIntroSeenKey, "1");
                }
            }
            SetPhase(EPhase::StartingCombat);
        }
        if (PlayerDead) {
            SetPhase(EPhase::Defeated);
            mBossReturnTime = GetWorld()->GetTimeSeconds() + DefeatDisplaySeconds;
            return;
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
