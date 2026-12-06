-- 월드 교체를 견뎌야 하는 Pawn 인계값과 포탈 사용 시점의 누적 처치 수는 GameInstance 세션에 보관
-- 겹침 횟수와 요청 대기 여부는 이 필드의 포탈에서만 유효하므로 월드의 Portal 표가 소유
local SnapshotKey = "Ossuary.PlayerHandoff"
local CheckpointKey = "Ossuary.PortalKills"
local HunterKey = "Ossuary.HunterHandoff"
local BossMap, BossEntry = "Maps/BossArena.masset", "BossEntry"
local LastX, LastY, LastZ, LastCombat
local Portal

local function Capture()
    local Pawn = World.GetPlayerPawn()
    -- 실패 후 재생성된 Pawn의 기본값이 복구 직전의 세션 값을 덮어쓰는 현상 방지
    if not Pawn or Portal.Returning then
        return false
    end

    -- A가 아직 복원하지 못한 전투 데이터 우선 보존. 그 밖에는 현재 Pawn의 선택적 직렬화 결과 사용
    local Combat = Portal.SavedCombat or (World.CaptureOssuaryCombatState and World.CaptureOssuaryCombatState(Pawn)) or ""
    local Scale = Pawn:GetActorTransform().Scale
    if Scale.x == LastX and Scale.y == LastY and Scale.z == LastZ and Combat == LastCombat then
        return true
    end
    -- 첫 줄은 C가 읽는 스케일, 줄바꿈 뒤는 A의 복원 함수에 그대로 전달할 전투 데이터
    local Snapshot = string.format("%.9g %.9g %.9g\n%s", Scale.x, Scale.y, Scale.z, Combat)
    if not World.SetSessionValue(SnapshotKey, Snapshot) then
        return false
    end
    LastX, LastY, LastZ, LastCombat = Scale.x, Scale.y, Scale.z, Combat
    return true
end

function BeginPlay()
    -- 같은 월드의 핫 리로드는 새 Capture 함수만 연결하고, 기존 접촉 수와 요청 대기 상태 보존
    Portal = World.OssuaryPortal
    World.CaptureOssuaryPlayerHandoff = Capture
    if Portal then return end
    Portal = { Contacts = 0 }
    World.OssuaryPortal = Portal
    -- 접수 때 남긴 처치 수와 로더 오류가 함께 확인될 때만 이전 필드의 복구로 판정
    Portal.Error = tonumber(World.GetSessionValue(CheckpointKey)) and World.GetLastLevelTransitionError()
    Portal.Returning = Portal.Error ~= nil
    if not Portal.Returning then
        World.SetSessionValue(SnapshotKey, "")
        World.SetSessionValue(HunterKey, "")
        World.DiscardPlayerTravelState()
    end
    World.SetSessionValue("Ossuary.BossPhase", "Field")
end

function OnOverlap(Other)
    -- 컴포넌트 겹침을 보낸 액터와 현재 빙의된 Pawn의 UUID 대조. 같은 클래스의 NPC나 장비 겹침은 접촉 수에서 제외
    local Pawn = World.GetPlayerPawn()
    if not Pawn or not Other:IsValid() or Other.UUID ~= Pawn.UUID then return end
    if Portal.PawnId ~= Pawn.UUID then
        Portal.PawnId, Portal.Contacts = Pawn.UUID, 0
    end
    -- 한 Pawn의 여러 컴포넌트가 걸쳐도 0→1 진입만 처리. 해금으로 트리거가 켜질 때 이미 안에 있던 Pawn도 같은 경로 사용
    Portal.Contacts = Portal.Contacts + 1
    local Encounter = World.OssuaryEncounter
    if Portal.Contacts ~= 1 or Portal.Pending or not Encounter or not Encounter.PortalOpen then return end
    if not Capture() then return end
    local Hunter = Pawn:GetHunterHUDState()
    if Hunter and not World.CapturePlayerTravelState() then return end

    -- 반환값은 로더의 요청 접수 여부. 접수된 경우에만 출발 월드 해제에 대비해 실제 처치 수 보관
    Portal.Pending = World.RequestLevelTransitionWithLoadingScreen(BossMap, BossEntry, "UI/LoadingScreen_Boss.masset")
    if Portal.Pending then
        if World.CaptureBossDoorCamera then World.CaptureBossDoorCamera() end
        Portal.Error = nil
        World.SetSessionValue(CheckpointKey, tostring(Encounter.Kills))
        World.SetSessionValue(HunterKey, Hunter and "Pending" or "")
        -- 출발 월드 해제 전에 한 번 저장. 타이머 배치 전부터 열린 필드는 기존 플레이어 인계만 수행
        if World.GetRunTime then
            local Seconds = World.GetRunTime()
            World.SetSessionValue("Ossuary.FieldSeconds", tostring(Seconds))
        end
    else
        World.DiscardPlayerTravelState()
        Portal.Error = "Could not request level transition to " .. BossMap
    end
end

function OnEndOverlap(Other)
    -- 마지막 겹침이 끝나야 다음 진입 허용. 재빙의 전 Pawn의 늦은 이탈 통지로 새 Pawn의 접촉 수가 줄어드는 현상 방지
    if Other.UUID == Portal.PawnId then
        Portal.Contacts = math.max(0, Portal.Contacts - 1)
    end
end

function Tick()
    if Portal.Pending then
        -- 출발 월드가 살아 있는 실패 경로. 요청 대기와 세션의 복구 표식만 해제하고 현재 접촉 수는 유지
        -- 아직 포탈 안이면 재요청을 보류하고, 모든 컴포넌트가 빠져나간 뒤의 새 진입으로 재시도
        Portal.Error = World.GetLastLevelTransitionError()
        if not Portal.Error then return end
        Portal.Pending = false
        World.SetSessionValue(CheckpointKey, "")
        World.SetSessionValue(HunterKey, "")
        World.DiscardPlayerTravelState()
    end
    if Portal.Returning then
        -- 원래 필드가 해제된 실패 경로. 재생성된 필드의 Pawn에 스케일을 복원하고 계단의 트리거 밖(-X 3m)에 배치
        -- 포탈과 겹친 채 복귀해 같은 실패를 자동 반복하는 상황 방지
        local Pawn = World.GetPlayerPawn()
        if not Pawn then return end
        local Snapshot = World.GetSessionValue(SnapshotKey)
        local X, Y, Z, Combat = Snapshot:match("^([^ ]+) ([^ ]+) ([^\n]+)\n(.*)$")
        local Pose = Pawn:GetActorTransform()
        Pose.Location = Actor:GetActorLocation() - Vector.new(3, 0, 0)
        Pose.Scale = Vector.new(tonumber(X), tonumber(Y), tonumber(Z))
        if not Pawn:SetActorTransform(Pose) then return end
        if World.GetSessionValue(HunterKey) == "Pending" then
            if not World.RestorePlayerTravelState() then return end
            World.SetSessionValue(HunterKey, "")
            if World.RefreshCombatHUDPlayer then World.RefreshCombatHUDPlayer() end
        end
        Portal.SavedCombat = Combat ~= "" and Combat or nil
        Portal.Returning = false
        World.SetSessionValue(CheckpointKey, "")
    end
    -- A의 함수가 성공을 알릴 때까지 원본 데이터 유지. 그 전에 다시 진입해도 Capture가 같은 데이터를 다음 맵으로 인계
    if Portal.SavedCombat and World.RestoreOssuaryCombatState then
        local Pawn = World.GetPlayerPawn()
        if Pawn and World.RestoreOssuaryCombatState(Pawn, Portal.SavedCombat) then
            Portal.SavedCombat = nil
        end
    end
    -- 세션이 분리되는 EndPlay 전에 PostPhysics에서 변경분 저장
    Capture()
end
