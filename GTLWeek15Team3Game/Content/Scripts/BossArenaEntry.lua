local SnapshotKey = "Ossuary.PlayerHandoff"
local HunterKey = "Ossuary.HunterHandoff"
local PhaseKey = "Ossuary.BossPhase"
local IntroSeenKey = "Ossuary.BossIntroSeen"   -- AProjectGameModeBase가 인트로를 끝까지 본 뒤 "1"로 기록
local Scale, Combat, Ready, Started, PreviousX, CrossedEntry
local BossMusic = "Audio/BossTheme.mp3"
-- 도입부(0~23초)는 한 번만, 본 멜로디가 시작되는 23.15초부터 1페이즈가 한 호흡 잦아드는 97.97초까지 반복
local BossMusicLoopStart, BossMusicLoopEnd = 23.15, 97.97
local MusicAttempted, MusicPlaying

-- 보스 처치 연출: ENEMY FELLED 띠 + 효과음 → 곡이 끝나면 암전 → 크레딧이 끝까지 올라감 → 검은 화면 뒤 타이틀로
local FelledView = "UI/EnemyFelled.masset"
local CreditsView = "UI/EndingCredits.masset"
local FelledSound = "Audio/EnemyFelled.mp3"
local FelledNodes = { "BandCore", "Message" }
for Index = 1, 12 do
    FelledNodes[#FelledNodes + 1] = "BandTop" .. Index
    FelledNodes[#FelledNodes + 1] = "BandBottom" .. Index
end
for Index = 1, 6 do FelledNodes[#FelledNodes + 1] = "Glow" .. Index end
-- 노드 이름, 블록이 화면 가운데 멈췄을 때 왼쪽/위 (CreateEndingWidgets.ps1과 같은 값)
local CreditNodes = {
    { "Emblem", -230, -470 }, { "Jungle", -600, -152 }, { "Studio", -641, -80 }, { "Cohort", 140, -80 }, { "Team", -600, -5 },
    { "Member1", -600, 70 }, { "Member2", -600, 140 }, { "Member3", -600, 210 }, { "Member4", -600, 280 },
}
local SongSeconds = 7.13                               -- EnemyFelled.mp3 길이. 곡이 끝나면 암전
local FelledIn, FelledOut = 0.6, 1.0                   -- 띠는 0.6초 나타나고 곡 끝에 맞춰 1초 동안 사라짐
local BlackoutSeconds = 1.5
-- 엔딩 테마는 암전과 함께 시작해 마지막 이름이 화면 위로 빠지는 순간 끝나고, 끝부분은 서서히 줄임
local EndingTheme = "Audio/EndingTheme.mp3"
local EndingThemeSeconds, EndingThemeFade = 21.91, 2.5
-- 화면 아래(+1070)에서 출발해 마지막 이름이 화면 위로 완전히 빠질 때(-860)까지 곡 길이에 맞춘 일정한 속도로 올라감
local ScrollFrom, ScrollTo = 1070, -860
local ScrollSpeed = (ScrollFrom - ScrollTo) / (EndingThemeSeconds - BlackoutSeconds)
local TitleDelay = 3.5                                 -- 크레딧이 다 지나간 뒤 검은 화면 유지 시간
local TitleScene = "Maps/Field.masset"
local Ending

local function Smooth(Value)
    Value = math.max(0, math.min(1, Value))
    return Value * Value * (3 - 2 * Value)
end

local function SetFelledOpacity(Opacity)
    for _, Node in ipairs(FelledNodes) do UI.SetOpacity(FelledView, Node, Opacity) end
end

local function PlaceCredits(Offset)
    for _, Node in ipairs(CreditNodes) do UI.SetPosition(CreditsView, Node[1], Node[2], Node[3] + Offset) end
end

local function UpdateEndingMusic(E, Delta)
    if not E.Music or E.MusicDone then return end
    E.Music = E.Music + Delta
    local FadeStart = EndingThemeSeconds - EndingThemeFade
    if E.Music >= EndingThemeSeconds then
        E.MusicDone = true
        Audio.StopMusic()
    elseif E.Music > FadeStart then
        Audio.SetMusicVolume(1 - Smooth((E.Music - FadeStart) / EndingThemeFade))
    end
end

local function UpdateEnding(DeltaTime, Phase)
    if not Ending then
        if Phase ~= "VictoryCinematic" and Phase ~= "Cleared" then return end
        Ending = { Time = 0 }
        if UI.Show(FelledView, 110) then SetFelledOpacity(0) end
    end
    local E = Ending
    E.Time = E.Time + math.max(0, DeltaTime or 0)

    -- 보스 테마를 끊는 StopMusic과 겹치지 않도록 한 프레임 뒤 재생
    if not E.Sound and E.Time > 0.05 then
        E.Sound = true
        local Ok, Played = pcall(Audio.PlayMusic, FelledSound, 1, false)
        if not Ok or not Played then print("[BossArena] Failed to play " .. FelledSound) end
    end

    if not E.FelledDone then
        local T = E.Time
        local OutStart = SongSeconds - FelledOut
        local Opacity = T < FelledIn and Smooth(T / FelledIn)
            or (T < OutStart and 1 or 1 - Smooth((T - OutStart) / FelledOut))
        SetFelledOpacity(Opacity)
        if T >= SongSeconds then
            E.FelledDone = true
            UI.Remove(FelledView)
        end
    end

    -- 곡이 끝나면 암전 후 크레딧
    if not E.Blackout then
        if E.Time < SongSeconds + 0.05 then return end
        if not UI.Show(CreditsView, 120) then return end
        E.Blackout = 0
        UI.SetOpacity(CreditsView, "Shade", 0)
        PlaceCredits(ScrollFrom)
        local Ok, Played = pcall(Audio.PlayMusic, EndingTheme, 1, false)
        if Ok and Played then E.Music = 0 else print("[BossArena] Failed to play " .. EndingTheme) end
        return
    end

    local Delta = math.max(0, DeltaTime or 0)
    UpdateEndingMusic(E, Delta)
    if E.Blackout < BlackoutSeconds then
        E.Blackout = E.Blackout + Delta
        UI.SetOpacity(CreditsView, "Shade", Smooth(E.Blackout / BlackoutSeconds))
        return
    end

    if not E.ScrollDone then
        E.Offset = math.max(ScrollTo, (E.Offset or ScrollFrom) - ScrollSpeed * Delta)
        PlaceCredits(E.Offset)
        E.ScrollDone = E.Offset <= ScrollTo
        E.Black = 0
        return
    end

    -- 검은 화면으로 잠시 머문 뒤 타이틀(필드의 타이틀 단계)로 이동. 세션 시작 기록을 지워 타이틀 메뉴가 다시 뜨게 함
    E.Black = E.Black + Delta
    if not E.TitleRequested and E.Black >= TitleDelay then
        World.SetSessionValue("TitleMenu.StartField", "")
        World.SetSessionValue("Ossuary.BossReturnPending", "")
        World.SetSessionValue("Ossuary.BossDoorCamera", "")
        World.SetSessionValue(PhaseKey, "")
        E.TitleRequested = World.RequestLevelTransitionWithLoadingScreen(TitleScene, nil, "UI/LoadingScreen.masset")
    end
end

local function StopBossMusic()
    if MusicPlaying then
        Audio.StopMusic()
        MusicPlaying = false
    end
end

local function UpdateBossMusic()
    local Phase = World.GetProjectPhase and World.GetProjectPhase()
    if Phase == "Defeated" then
        -- Keep playing until the engine opens the loading screen.
        return
    end
    if Phase ~= "Combat" then
        StopBossMusic()
        return
    end
    if MusicAttempted then
        return
    end

    MusicAttempted = true
    local Ok, Playing = pcall(Audio.PlayMusic, BossMusic, 0.8, true, 0, BossMusicLoopStart, BossMusicLoopEnd)
    MusicPlaying = Ok and Playing == true
    if not MusicPlaying then
        print("[BossArena] Failed to play " .. BossMusic .. (Ok and "" or ": " .. tostring(Playing)))
    end
end

function BeginPlay()
    Ending = nil
    MusicAttempted, MusicPlaying = false, false
    if Audio.PreloadMusic then pcall(Audio.PreloadMusic, BossMusic, BossMusicLoopStart, BossMusicLoopEnd) end
    Ready, Started, PreviousX, CrossedEntry = false, false, nil, false
    Scale, Combat = nil, nil
    World.SetSessionValue(PhaseKey, "Entering")
    -- 목적지 시작 도중에도 로딩이 실패할 수 있어 BeginPlay에서는 세션을 읽고 해당 월드가 적용할 값만 분리
    local Snapshot = World.GetSessionValue(SnapshotKey)
    if Snapshot and Snapshot ~= "" then
        local X, Y, Z, Payload = Snapshot:match("^([^ ]+) ([^ ]+) ([^\n]+)\n(.*)$")
        if X then
            Scale = Vector.new(tonumber(X), tonumber(Y), tonumber(Z))
            Combat = Payload
        end
    end
end

-- [임시 테스트] 전투 중 M 키로 보스를 즉시 처치해 클리어 연출 확인. 출시 전 삭제
local function DebugKillBoss()
    if not Input.WasPressed(Key.M) then return end
    local Phase = World.GetProjectPhase and World.GetProjectPhase()
    if Phase and Phase ~= "Combat" then return end
    local Boss = World.FindActor("Malenia")
    if not Boss then return end
    pcall(function()
        Boss:GetAbilitySystem():ApplyEffectToSelf("GE_CharacterBase_DecreaseHealth", { ["Data.Damage"] = 1000000 })
    end)
end

function Tick(DeltaTime)
    DebugKillBoss()
    UpdateBossMusic()
    UpdateEnding(DeltaTime, World.GetProjectPhase and World.GetProjectPhase())
    if Started then
        return
    end
    local Pawn = World.GetPlayerPawn()
    if not Pawn then
        return
    end
    -- 전투 상태 복원이 지연돼도 입구에서 중앙으로 넘어간 첫 이동을 기억하고, 이번 입장에서만 사용
    local X = Pawn:GetActorLocation().x
    if PreviousX and PreviousX < -2 and X >= -2 then
        CrossedEntry = true
    end
    PreviousX = X
    if not Ready then
        if Scale then
            local Pose = Pawn:GetActorTransform()
            if Pose.Scale.x ~= Scale.x or Pose.Scale.y ~= Scale.y or Pose.Scale.z ~= Scale.z then
                Pose.Scale = Scale
                if not Pawn:SetActorTransform(Pose) then
                    return
                end
            end
            Scale = nil
        end
        -- A가 새 Pawn에 전투 상태를 복원할 때까지 준비 대기
        if Combat and Combat ~= "" then
            if not World.RestoreOssuaryCombatState or not World.RestoreOssuaryCombatState(Pawn, Combat) then
                return
            end
            Combat = nil
        end
        if World.GetSessionValue(HunterKey) == "Pending" then
            if not World.RestorePlayerTravelState() then return end
            World.SetSessionValue(HunterKey, "")
            if World.RefreshCombatHUDPlayer then World.RefreshCombatHUDPlayer() end
        end
        Ready = World.SetSessionValue(PhaseKey, "Ready")
        if not Ready then
            return
        end
        -- 새 Pawn에 스케일·전달받은 전투 데이터를 적용하고 Ready 기록까지 성공한 뒤 두 복구 키 소비
        -- 그 전에 목적지 시작이 실패하면 필드가 같은 처치 수와 플레이어 정보로 재구성될 수 있도록 원본 보존
        World.SetSessionValue(SnapshotKey, "")
        World.SetSessionValue("Ossuary.PortalKills", "")
    end
    -- 인트로를 아직 못 봤으면 로딩이 끝나 준비된 즉시 컷씬을 시작하고, 이미 봤으면(재도전) 입구를 넘을 때 전투를 시작
    local IntroPending = World.GetProjectPhase and World.GetProjectPhase() and World.GetSessionValue(IntroSeenKey) ~= "1"
    if CrossedEntry or IntroPending then
        if World.GetProjectPhase and World.GetProjectPhase() then
            Started = World.NotifyBossArenaEntered()
            return
        end
        -- 기존 검증 맵은 이전 GameMode에서 직접 보스 전투를 시작한다.
        local Boss = World.FindActor("Malenia")
        if Boss and Boss:StartCombat() then
            Started = World.SetSessionValue(PhaseKey, "Started")
        end
    end
end

function EndPlay()
    StopBossMusic()
    if Ending then
        if Ending.Music and not Ending.MusicDone then Audio.StopMusic() end
        UI.Remove(FelledView)
        UI.Remove(CreditsView)
        Ending = nil
    end
end
