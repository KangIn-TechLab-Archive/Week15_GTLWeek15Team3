local Wraiths
local Elapsed
local Finished
local Encounter, TriggerBox, PortalVeil
local KillScore = 100
local RestoredKills
-- 각 석관의 등장 간격과 상승 시간
local Stagger = 0.28
local RiseTime = 1.4
-- 전투실 출입구와 양옆 동선을 포함한 감지 반경
local EncounterHalfLength = 15.5
local EncounterHalfWidth = 12.5

local function RefreshEncounter()
    -- 등장·사망 통지 때 석관 목록에서 남은 증원, 생존 수, 처치 수를 함께 산출
    -- 첫 노출 전 사망한 항목은 증원에서 제외. 실제 교전에 등장한 망령의 사망에만 점수 부여
    -- 재생성 필드의 석관 목록은 비어 있으므로 직전 전멸 시점의 처치 수를 집계의 시작값으로 사용
    local Remaining, Alive, Kills = 0, 0, RestoredKills or 0
    for _, Wraith in ipairs(Wraiths) do
        if Wraith.Visible then
            if Wraith.Dead then
                Kills = Kills + 1
            else
                Alive = Alive + 1
            end
        elseif not Wraith.Dead then
            Remaining = Remaining + 1
        end
    end

    -- 처치 수에서 점수를 계산해 중복 가산 방지. 생존자가 0이어도 다음 증원이 남았으면 포탈 잠금 유지
    local Score = Kills * KillScore
    local Open = Remaining == 0 and Alive == 0
    -- 같은 집계로 재진입한 경우 세션 기록·포탈 상태 변경·UI 알림 생략
    if Remaining == Encounter.Remaining and Alive == Encounter.Alive and Kills == Encounter.Kills and Score == Encounter.Score then
        return
    end
    if Score ~= Encounter.Score then
        -- 현재 점수를 세션에 기록해 맵 전환 뒤에도 조회 가능. 석관별 상태와 액터 참조는 필드 월드에서 관리
        World.SetSessionValue("Ossuary.Score", tostring(Score))
    end
    if Open ~= Encounter.PortalOpen then
        -- 열린 상태에서 균열 표시와 겹침 감지만 활성화. 잠긴 상태에서 균열 은폐와 트리거 충돌 해제
        PortalVeil:SetHiddenInGame(not Open)
        TriggerBox:SetCollisionEnabled(Open and CollisionEnabled.QueryOnly or CollisionEnabled.NoCollision)
    end
    -- UI 콜백이 월드 상태를 다시 읽거나 다른 사망을 처리할 수 있으므로 알림 전에 이번 집계 전체 반영
    Encounter.Remaining, Encounter.Alive, Encounter.Kills = Remaining, Alive, Kills
    Encounter.Score, Encounter.PortalOpen = Score, Open
    if World.OnOssuaryEncounterChanged then
        World.OnOssuaryEncounterChanged(Remaining, Alive, Kills, Score, Open)
    end
end

local function RecordDeath(Id)
    -- 이 필드에 등록된 UUID의 첫 사망만 수락. 같은 프레임에 쓰러진 다른 UUID는 각각 독립 처리
    for _, Wraith in ipairs(Wraiths) do
        if Wraith.Id == Id and not Wraith.Dead then
            -- Dead로 중복 사망 통보 차단. Done으로 진행 중인 상승을 끝내 다음 틱의 사체 이동·노출 방지
            Wraith.Dead, Wraith.Done = true, true
            RefreshEncounter()
            return
        end
    end
end

local function BindEncounter()
    TriggerBox = World.FindActor("PortalTrigger"):GetComponentByName("TriggerBox")
    PortalVeil = World.FindActor("PortalSeal"):GetComponentByClass("UStaticMeshComponent")
    -- 같은 월드의 집계 표를 재사용하고 새 석관 목록을 참조하는 사망 처리 함수로 교체
    -- 최초 바인딩 때도 집계해 첫 적이 나타나기 전에 포탈과 점수의 초기 상태 적용
    Encounter = World.OssuaryEncounter or {}
    Encounter.RecordDeath = RecordDeath
    World.OssuaryEncounter = Encounter
    RefreshEncounter()
end

function BeginPlay()
    -- 같은 월드에서 스크립트가 교체되면 기존 석관 목록과 경과 시간을 승계. 추적 중인 망령과 사체를 지하로 다시 옮기는 현상 방지
    local Resume = World.OssuaryRiseResume
    if Resume then
        Wraiths, Elapsed, Finished = Resume.Wraiths, Resume.Elapsed, Resume.Finished
        RestoredKills = Resume.RestoredKills
        World.OssuaryRiseResume = nil
        -- 리로드 이전에 전투 Lua가 처리한 사망까지 UUID로 대조. 사체 복원 후 한 번 집계해 중간 생존 상태 알림 방지
        for _, Wraith in ipairs(Wraiths) do
            local Combat = World.OssuaryCombat and World.OssuaryCombat[Wraith.Id]
            if Combat and Combat.State == "Dead" then
                Wraith.Dead, Wraith.Done = true, true
            end
        end
        BindEncounter()
        return
    end
    Wraiths = {}
    Elapsed = nil
    -- 포탈 전환 오류와 접수 당시의 처치 수가 모두 있을 때만 전멸 상태 승계. 새 판은 기존 등장 순서로 시작
    if World.GetLastLevelTransitionError() then
        RestoredKills = tonumber(World.GetSessionValue("Ossuary.PortalKills"))
    end
    Finished = RestoredKills ~= nil

    -- 에디터에서 지정한 도착 위치 보존과 지하 은폐
    -- 안쪽 8자리와 바깥쪽 16자리를 모두 사용할 수 있도록 01~24번까지 검색. 맵에 배치되어 메시가 있는 망령만 등장 목록에 등록
    for Index = 1, 24 do
        local Wraith = World.FindActor(string.format("OssuaryWraith%02d", Index))
        local Mesh = Wraith and Wraith:GetSkeletalMeshComponent()
        if Wraith and RestoredKills then
            -- 복구 맵이 새로 만든 망령은 목록 등록 전에 제거. 새 사망 이벤트 없이 저장한 점수와 열린 포탈 복원
            World.DestroyActor(Wraith)
        elseif Mesh then
            local Grave = Wraith:GetActorLocation()
            local Depth = 1.85 * math.abs(Wraith:GetActorTransform().Scale.z) + 0.06
            Mesh:SetHiddenInGame(true)
            Wraith:SetActorLocation(Grave - Vector.new(0, 0, math.max(4, Depth)))
            table.insert(Wraiths, {
                Actor = Wraith,
                -- 전투 Lua가 사망을 통보할 때 석관 목록의 같은 망령을 찾는 액터 UUID
                Id = Wraith.UUID,
                Mesh = Mesh,
                Grave = Grave,
                Depth = Depth,
                Delay = (Index - 1) * Stagger
            })
        end
    end
    BindEncounter()
end

function Tick(DeltaTime)
    if not Wraiths or Finished or DeltaTime <= 0 then
        return
    end

    if not Elapsed then
        -- 플레이어의 전투 마당 첫 진입에서 등장 시작
        local Pawn = World.GetPlayerPawn()
        if not Pawn or not Pawn:IsValid() then return end
        local Offset = Pawn:GetActorLocation() - Actor:GetActorLocation()
        if math.abs(Offset.x) > EncounterHalfLength or math.abs(Offset.y) > EncounterHalfWidth or math.abs(Offset.z) > 3.5 then
            return
        end
        Elapsed = 0
    end

    Elapsed = Elapsed + DeltaTime
    local Pending = false
    for _, Wraith in ipairs(Wraiths) do
        if not Wraith.Done and Wraith.Actor:IsValid() and Wraith.Mesh:IsValid() then
            local T = (Elapsed - Wraith.Delay) / RiseTime
            if T >= 0 then
                T = math.min(T, 1)
                local Rise = T * T * (3 - 2 * T)
                Wraith.Actor:SetActorLocation(Wraith.Grave - Vector.new(0, 0, (1 - Rise) * Wraith.Depth))
                -- 첫 노출 알림에서 이 망령이 죽으면 RecordDeath가 Done을 확정하므로 상승 진행도부터 기록
                Wraith.Done = T == 1
                if not Wraith.Visible then
                    -- 각 망령의 노출 시점에 등장 모션 시작, 이후 대기 루프 전환은 애니메이션 그래프에서 담당
                    Wraith.Mesh:SetAnimGraphBool("Rising", true)
                    Wraith.Mesh:SetHiddenInGame(false)
                    Wraith.Visible = true
                    RefreshEncounter()
                end
            end
            if not Wraith.Done then Pending = true end
        end
    end

    Finished = not Pending
end

function EndPlay(Reloading)
    if Reloading then
        -- Lua 인스턴스만 교체되므로 현재 상승 진행도 보관. 실제 월드 종료에서만 아래 석관 위치 복원 실행
        World.OssuaryRiseResume = { Wraiths = Wraiths, Elapsed = Elapsed, Finished = Finished, RestoredKills = RestoredKills }
        return
    end
    -- 실제 월드 종료 시 석관 목록을 참조하는 사망 처리 함수 해제. 세션에 기록한 점수는 다음 맵까지 보존
    World.OssuaryEncounter = nil
    if not Wraiths then
        return
    end
    -- 같은 월드를 다시 시작할 때 사용할 석관 위치와 은폐 상태 복원
    for _, Wraith in ipairs(Wraiths) do
        if Wraith.Actor:IsValid() and Wraith.Mesh:IsValid() then
            Wraith.Actor:SetActorLocation(Wraith.Grave)
            Wraith.Mesh:SetHiddenInGame(true)
        end
    end
    Wraiths = nil
end
