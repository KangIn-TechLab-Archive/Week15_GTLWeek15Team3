local SnapshotKey = "Ossuary.PlayerHandoff"
local PhaseKey = "Ossuary.BossPhase"
local Scale, Combat, Ready, Started, PreviousX

function BeginPlay()
    Ready, Started, PreviousX = false, false, nil
    Scale, Combat = nil, nil
    World.SetSessionValue(PhaseKey, "Entering")
    local Snapshot = World.GetSessionValue(SnapshotKey)
    if Snapshot and Snapshot ~= "" then
        local X, Y, Z, Payload = Snapshot:match("^([^ ]+) ([^ ]+) ([^\n]+)\n(.*)$")
        if X then
            Scale = Vector.new(tonumber(X), tonumber(Y), tonumber(Z))
            Combat = Payload
        end
        -- 보스방 단독 재실행과 구분하기 위한 일회성 소비
        World.SetSessionValue(SnapshotKey, "")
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
        end
        Ready = World.SetSessionValue(PhaseKey, "Ready")
        if not Ready then
            return
        end
    end
    local X = Pawn:GetActorLocation().x
    if PreviousX and PreviousX < -2 and X >= -2 then
        -- 입구에서 중앙 방향으로 경계를 넘을 때 B에게 첫 패턴 시작 신호 전달
        Started = World.SetSessionValue(PhaseKey, "Started")
    end
    PreviousX = X
end
