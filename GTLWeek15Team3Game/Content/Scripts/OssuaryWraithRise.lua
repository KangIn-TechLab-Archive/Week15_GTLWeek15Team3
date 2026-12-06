-- 필드에 배치한 24기를 빌려 쓰는 풀. 석관은 6개의 출구이며 어떤 망령이든 다음 출구에서 등장 가능
local Pool, Encounter, TriggerBox, PortalVeil
local Capacity, WaveSize, WavePeriod = 24, 6, 4.0
local MaxWaves = 5
local RiseTime = 1.4
local EncounterHalfLength, EncounterHalfWidth = 15.5, 12.5

local function Publish()
    -- Remaining은 현재 전투에 나오지 않은 풀 개체 수(사망 연출 포함). 포탈은 여섯 출구의 최초 처치로 별도 판정
    local Alive = 0
    for _, Wraith in ipairs(Pool.Wraiths) do
        if Wraith.State == "Rising" or Wraith.State == "Alive" then Alive = Alive + 1 end
    end
    local Graves, ClearedGraves = #Pool.Graves, 0
    for _, Grave in ipairs(Pool.Graves) do
        if Grave.Cleared then ClearedGraves = ClearedGraves + 1 end
    end
    local Open = ClearedGraves == Graves and (Graves > 0 or Encounter.PortalOpen == true)
    local Remaining = #Pool.Wraiths - Alive
    if Remaining == Encounter.Remaining and Alive == Encounter.Alive and Pool.Kills == Encounter.Kills
        and Open == Encounter.PortalOpen and Graves == Encounter.Graves and ClearedGraves == Encounter.ClearedGraves then return end

    local KillsChanged, GateChanged = Pool.Kills ~= Encounter.Kills, Open ~= Encounter.PortalOpen
    -- 충돌 활성화나 UI 알림에서 곧바로 포탈 진입·추가 사망이 발생해도 완성된 집계를 읽도록 먼저 공개
    Encounter.Remaining, Encounter.Alive, Encounter.Kills = Remaining, Alive, Pool.Kills
    Encounter.PortalOpen = Open
    Encounter.Graves, Encounter.ClearedGraves = Graves, ClearedGraves
    if KillsChanged and World.OssuaryPortal and World.OssuaryPortal.Pending then
        World.SetSessionValue("Ossuary.PortalKills", tostring(Pool.Kills))
    end
    if Open and (GateChanged or KillsChanged) then
        World.SetSessionValue("Ossuary.BossDoorKills", tostring(Pool.Kills))
    end
    if GateChanged then
        PortalVeil:SetHiddenInGame(not Open)
        TriggerBox:SetCollisionEnabled(Open and CollisionEnabled.QueryOnly or CollisionEnabled.NoCollision)
    end
    if World.OnOssuaryEncounterChanged then
        World.OnOssuaryEncounterChanged(Encounter.Remaining, Encounter.Alive, Encounter.Kills, Encounter.PortalOpen)
    end
end

local function RecordDeath(Id, LifeId)
    for _, Wraith in ipairs(Pool.Wraiths) do
        if Wraith.Id == Id and Wraith.LifeId == LifeId and (Wraith.State == "Rising" or Wraith.State == "Alive") then
            -- 처치 수는 UUID와 생명 번호당 한 번, 해금은 이 생명이 실제 등장한 석관당 한 번
            Wraith.State = "Corpse"
            Pool.Graves[Wraith.GraveIndex].Cleared = true
            Pool.Kills = Pool.Kills + 1
            Publish()
            return
        end
    end
end

local function Park(Wraith)
    -- 사망 클립을 끝까지 보여 준 뒤 은폐. GAS 사망 태그와 비충돌 상태는 다음 대여 시점까지 유지
    Wraith.State = "Waiting"
    Wraith.Mesh:SetHiddenInGame(true)
    Wraith.Actor:SetActorLocation(Wraith.Grave - Vector.new(0, 0, math.max(4, Wraith.Depth)))
end

local function SpawnWave()
    -- 한 파동에서 풀을 최대 한 바퀴만 탐색. 살아 있는 개체와 재생 중인 사체는 건너뛰고 대여 가능한 수만 소환
    local Spawned = 0
    for _ = 1, #Pool.Wraiths do
        local Wraith = Pool.Wraiths[Pool.NextWraith]
        Pool.NextWraith = Pool.NextWraith % #Pool.Wraiths + 1
        if Wraith.State == "Waiting" then
            local Combat = World.OssuaryCombat and World.OssuaryCombat[Wraith.Id]
            local LifeId = Wraith.LifeId + 1
            if Combat and Combat.BeginLife and Combat.BeginLife(LifeId) then
                local GravePose = Pool.Graves[Pool.NextGrave].Pose
                Wraith.GraveIndex, Wraith.RiseAt = Pool.NextGrave, Pool.Elapsed
                Wraith.State, Wraith.LifeId = "Rising", LifeId
                Pool.NextGrave = Pool.NextGrave % #Pool.Graves + 1

                -- 이전 생명이 죽은 장소·방향을 지우고, 이 출구의 지하에서 같은 액터와 메시로 상승 시작
                local Pose = Wraith.Actor:GetActorTransform()
                Pose.Location, Pose.Rotation = GravePose.Location - Vector.new(0, 0, Wraith.Depth), GravePose.Rotation
                Wraith.Actor:SetActorTransform(Pose)
                Wraith.Mesh:SetAnimGraphBool("Rising", true)
                Wraith.Mesh:SetHiddenInGame(false)
                Spawned = Spawned + 1
                if Spawned == WaveSize then break end
            end
        end
    end
    -- Waiting 개체가 실제로 등장한 파동만 소환 횟수에 포함
    if Spawned > 0 then
        Pool.WavesSpawned = Pool.WavesSpawned + 1
        Publish()
    end
end

local function RestoreOldPool()
    -- 이전 6기 필드에서 Lua만 교체한 경우 기존 액터·피격 체력·처치 기록 유지. 추가 예비 액터는 새 Field를 열 때 배치
    Pool.Graves = {}
    Pool.NextWraith, Pool.NextGrave = 1, 1
    Pool.NextWave = Pool.Elapsed and Pool.Elapsed + WavePeriod or 0
    Pool.Kills = Pool.Kills or Encounter.Kills or 0
    for Index, Wraith in ipairs(Pool.Wraiths) do
        Wraith.GraveIndex = (Index - 1) % WaveSize + 1
        if not Wraith.State then
            -- 최초 등장만 지원하던 구버전의 Visible·Done·Dead를 현재 생명과 상승 단계로 변환
            Wraith.LifeId, Wraith.RiseAt = Wraith.Visible and 1 or 0, Wraith.Delay
            Wraith.Cleared = Wraith.Visible == true and Wraith.Dead == true
            if Wraith.Cleared then
                Wraith.State = "Corpse"
            elseif Wraith.Visible then
                Wraith.State = Wraith.Done and "Alive" or "Rising"
            else
                Wraith.State = "Waiting"
            end
            local Combat = World.OssuaryCombat and World.OssuaryCombat[Wraith.Id]
            if Combat and Wraith.Visible then Combat.LifeId = Wraith.LifeId end
        end
        if Index <= WaveSize then
            local Pose = Wraith.Actor:GetActorTransform()
            Pose.Location = Wraith.Grave
            Pool.Graves[Index] = { Pose = Pose, Cleared = false }
        end
        if Wraith.Cleared then Pool.Graves[Wraith.GraveIndex].Cleared = true end
    end
end

function BeginPlay()
    TriggerBox = World.FindActor("PortalTrigger"):GetComponentByName("TriggerBox")
    PortalVeil = World.FindActor("PortalSeal"):GetComponentByClass("UStaticMeshComponent")
    Encounter = World.OssuaryEncounter or {}
    World.OssuaryEncounter = Encounter
    Encounter.RecordDeath = RecordDeath

    Pool = World.OssuaryRiseResume
    if Pool then
        World.OssuaryRiseResume = nil
        if not Pool.Graves then RestoreOldPool() end
        if Pool.WavesSpawned == nil then
            -- 횟수 필드가 없는 구버전 풀은 이미 시작한 생명 수로 소환 횟수 복원
            local StartedLives = 0
            for _, Wraith in ipairs(Pool.Wraiths) do
                StartedLives = StartedLives + (Wraith.LifeId or 0)
            end
            Pool.WavesSpawned = math.ceil(StartedLives / WaveSize)
        end
        for _, Wraith in ipairs(Pool.Wraiths) do
            local Combat = World.OssuaryCombat and World.OssuaryCombat[Wraith.Id]
            if Combat and Combat.State == "Dead" then RecordDeath(Wraith.Id, Combat.LifeId) end
        end
    else
        local BossReturn = World.GetSessionValue("Ossuary.BossReturnPending") == "1"
        local Checkpoint = World.GetLastLevelTransitionError() and tonumber(World.GetSessionValue("Ossuary.PortalKills"))
        if BossReturn then
            Checkpoint = tonumber(World.GetSessionValue("Ossuary.BossDoorKills")) or WaveSize
        end
        -- 보스방에서 복귀하면 열린 문과 처치 수를 복원한다. 증원은 다시 광장에 접근할 때 시작한다.
        local RecoveringPortal = Checkpoint ~= nil and not BossReturn
        Pool = { Wraiths = {}, Graves = {}, Kills = Checkpoint or 0, WavesSpawned = 0, Elapsed = RecoveringPortal and 0 or nil,
                 NextWave = RecoveringPortal and WavePeriod or 0, NextWraith = 1, NextGrave = 1 }
        for Index = 1, Capacity do
            local ActorRef = World.FindActor(string.format("OssuaryWraith%02d", Index))
            local Mesh = ActorRef and ActorRef:GetSkeletalMeshComponent()
            if Mesh then
                local Pose = ActorRef:GetActorTransform()
                if Index <= WaveSize then
                    table.insert(Pool.Graves, { Pose = Pose, Cleared = Checkpoint ~= nil })
                end
                local Wraith = { Id = ActorRef.UUID, Actor = ActorRef, Mesh = Mesh, Grave = ActorRef:GetActorLocation(),
                                 Depth = 1.85 * math.abs(Pose.Scale.z) + 0.06, LifeId = 0 }
                table.insert(Pool.Wraiths, Wraith)
                Park(Wraith)
            end
        end
    end
    Publish()
end

function Tick(DeltaTime)
    if DeltaTime <= 0 then return end
    if not Pool.Elapsed then
        local Pawn = World.GetPlayerPawn()
        if not Pawn or not Pawn:IsValid() then return end
        local Offset = Pawn:GetActorLocation() - Actor:GetActorLocation()
        if math.abs(Offset.x) > EncounterHalfLength or math.abs(Offset.y) > EncounterHalfWidth or math.abs(Offset.z) > 3.5 then return end
        Pool.Elapsed = 0
    end
    Pool.Elapsed = Pool.Elapsed + DeltaTime
    for _, Wraith in ipairs(Pool.Wraiths) do
        if Wraith.State == "Corpse" and Wraith.Mesh:IsAnimGraphPlayerFinished("Wraith Death") then
            Park(Wraith)
        elseif Wraith.State == "Rising" then
            local T = math.min((Pool.Elapsed - Wraith.RiseAt) / RiseTime, 1)
            local Rise = T * T * (3 - 2 * T)
            Wraith.Actor:SetActorLocation(Pool.Graves[Wraith.GraveIndex].Pose.Location - Vector.new(0, 0, (1 - Rise) * Wraith.Depth))
            if T == 1 then Wraith.State = "Alive" end
        end
    end
    if Pool.WavesSpawned < MaxWaves and Pool.Elapsed >= Pool.NextWave and #Pool.Graves > 0 then
        -- 정원이 찼거나 프레임 하나가 길어져도 지나간 파동은 누적하지 않고 다음 4초 경계 유지
        Pool.NextWave = Pool.Elapsed + WavePeriod - (Pool.Elapsed - Pool.NextWave) % WavePeriod
        SpawnWave()
    end
end

function EndPlay(Reloading)
    if Reloading then
        -- 월드 내 핫 리로드에서는 파동 시각·풀 커서·석관 처치 기록과 현재 생명을 함께 승계
        World.OssuaryRiseResume = Pool
        return
    end
    World.OssuaryEncounter = nil
    if not Pool then return end
    for _, Wraith in ipairs(Pool.Wraiths) do
        if Wraith.Actor:IsValid() and Wraith.Mesh:IsValid() then
            Wraith.Actor:SetActorLocation(Wraith.Grave)
            Wraith.Mesh:SetHiddenInGame(true)
        end
    end
    Pool = nil
end
