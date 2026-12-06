local SnapshotKey = "Ossuary.PlayerHandoff"
local HunterKey = "Ossuary.HunterHandoff"
local PhaseKey = "Ossuary.BossPhase"
local IntroSeenKey = "Ossuary.BossIntroSeen"   -- AProjectGameModeBase가 인트로를 끝까지 본 뒤 "1"로 기록
local Scale, Combat, Ready, Started, PreviousX, CrossedEntry
local BossMusic = "Audio/BossTheme.mp3"
-- 도입부(0~23초)는 한 번만, 본 멜로디가 시작되는 23.15초부터 1페이즈가 한 호흡 잦아드는 97.97초까지 반복
local BossMusicLoopStart, BossMusicLoopEnd = 23.15, 97.97
local MusicAttempted, MusicPlaying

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

function Tick()
    UpdateBossMusic()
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
end
