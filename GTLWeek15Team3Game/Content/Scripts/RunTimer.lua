-- 한 판의 경과 초는 현재 월드에서 누적. 포탈 접수 시의 필드 구간과 최종 기록만 GameInstance에 보관
local Elapsed, Cleared, Running, IsBoss, VictoryRecorded

local function GetRunTime()
    return Elapsed, Cleared
end

local function OnBossDead(Count)
    if Count > 0 and not Cleared then
        -- 말레니아의 GAS 사망 확정 시점에 기록 고정. 사망 모션과 처치 후 대기 시간 제외
        Cleared = true
        World.SetSessionValue("Ossuary.ClearTime", tostring(Elapsed))
    end
end

function BeginPlay()
    IsBoss = Script.Name == "BossRunTimer"
    local Result
    if IsBoss then Result = tonumber(World.GetSessionValue("Ossuary.ClearTime")) end
    local Previous = World.GetRunTime and World.GetRunTime()
    -- 핫 리로드는 현재 초를 승계. 전환에 실패해 다시 만들어진 필드는 포탈 접수 시점부터 재개
    local StartingNewGame = not IsBoss and World.GetSessionValue("TitleMenu.StartField") == "Pending"
    Elapsed = Previous or Result or (not StartingNewGame and tonumber(World.GetSessionValue("Ossuary.FieldSeconds")))
    if not IsBoss then Elapsed = Elapsed or 0 end
    -- 필드를 거치지 않은 보스방 단독 PIE는 Elapsed가 nil이므로 한 판의 클리어 기록에서 제외
    local Phase = World.GetProjectPhase and World.GetProjectPhase()
    VictoryRecorded = Result ~= nil
    Cleared, Running = VictoryRecorded and Phase ~= "VictoryCinematic", false
    World.GetRunTime = GetRunTime
end

function Tick(DeltaTime)
    if Cleared or Elapsed == nil then return end
    local Phase = World.GetProjectPhase and World.GetProjectPhase()
    if Phase then
        if Phase == "VictoryCinematic" or Phase == "Cleared" then
            if not VictoryRecorded then
                VictoryRecorded = true
                World.SetSessionValue("Ossuary.ClearTime", tostring(Elapsed))
            end
            Cleared = Phase == "Cleared"
            return
        end
        local Counting = Phase == "Field" or Phase == "Combat"
            or (Phase == "AwaitingEntry" and World.GetSessionValue("Ossuary.BossPhase") == "Ready")
        if not Counting then return end
    elseif not Running then
        if IsBoss then
            -- 목적지의 모든 액터가 시작되고 플레이어 상태가 복원된 뒤, 보스의 사망 태그를 한 번만 구독
            local Phase = World.GetSessionValue("Ossuary.BossPhase")
            if Phase ~= "Ready" and Phase ~= "Started" then return end
            local Boss = World.FindActor("Malenia")
            if not Boss then return end
            local ASC = Boss:GetAbilitySystem()
            ASC:OnTagChanged("State.Dead", OnBossDead)
            if ASC:HasTag("State.Dead") then
                OnBossDead(1)
                return
            end
        elseif World.GetSessionValue("TitleMenu.StartField") ~= "Playing" or not World.GetPlayerPawn() then
            return
        end
        Running = true
    end

    -- 입장 전 대기와 이동도 플레이 시간에 포함. 포탈 로딩 화면 및 실패 복구 중인 필드의 틱은 제외
    local Portal = World.OssuaryPortal
    if not Portal or (not Portal.Pending and not Portal.Returning) then
        Elapsed = Elapsed + DeltaTime
    end
end

function EndPlay(Reloading)
    -- 같은 월드에서 스크립트만 교체할 때 다음 BeginPlay가 마지막 초를 읽도록 조회 함수 보존
    if not Reloading then World.GetRunTime = nil end
end
