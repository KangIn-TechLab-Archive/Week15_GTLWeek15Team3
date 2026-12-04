local SnapshotKey = "Ossuary.PlayerHandoff"
local LastX, LastY, LastZ, LastCombat

local function Capture()
    local Pawn = World.GetPlayerPawn()
    if not Pawn then
        return false
    end

    -- A의 선택적 콜백에서 현재 Pawn의 전투 상태 수집
    local Combat = World.CaptureOssuaryCombatState and World.CaptureOssuaryCombatState(Pawn) or ""
    local Scale = Pawn:GetActorTransform().Scale
    if Scale.x == LastX and Scale.y == LastY and Scale.z == LastZ and Combat == LastCombat then
        return true
    end
    local Snapshot = string.format("%.9g %.9g %.9g\n%s", Scale.x, Scale.y, Scale.z, Combat)
    if not World.SetSessionValue(SnapshotKey, Snapshot) then
        return false
    end
    LastX, LastY, LastZ, LastCombat = Scale.x, Scale.y, Scale.z, Combat
    return true
end

function BeginPlay()
    -- 새 필드 시작 시 이전 입장 데이터 초기화
    LastX, LastY, LastZ, LastCombat = nil, nil, nil, nil
    World.SetSessionValue(SnapshotKey, "")
    World.SetSessionValue("Ossuary.BossPhase", "Field")
    -- 게임플레이 Lua의 즉시 전환 요청 전 저장 함수
    World.CaptureOssuaryPlayerHandoff = Capture
    Capture()
end

function Tick()
    -- 세션이 분리되는 EndPlay 전에 PostPhysics에서 변경분 저장
    Capture()
end
