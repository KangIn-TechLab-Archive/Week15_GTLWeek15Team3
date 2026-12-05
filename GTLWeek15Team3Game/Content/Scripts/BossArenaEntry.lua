local SnapshotKey = "Ossuary.PlayerHandoff"
local HunterKey = "Ossuary.HunterHandoff"
local PhaseKey = "Ossuary.BossPhase"
local Scale, Combat, Ready, Started, PreviousX

function BeginPlay()
    Ready, Started, PreviousX = false, false, nil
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
    if Started then
        return
    end
    local Pawn = World.GetPlayerPawn()
    if not Pawn then
        return
    end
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
    local X = Pawn:GetActorLocation().x
    if PreviousX and PreviousX < -2 and X >= -2 then
        -- 입구에서 중앙 방향으로 경계를 넘을 때 B에게 첫 패턴 시작 신호 전달
        Started = World.SetSessionValue(PhaseKey, "Started")
    end
    PreviousX = X
end
