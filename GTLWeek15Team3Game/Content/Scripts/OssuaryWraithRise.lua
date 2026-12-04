local Wraiths
local Elapsed
local Finished
-- 각 석관의 등장 간격과 상승 시간
local Stagger = 0.28
local RiseTime = 1.4
-- 전투실 출입구와 양옆 동선을 포함한 감지 반경
local EncounterHalfLength = 15.5
local EncounterHalfWidth = 12.5

function BeginPlay()
    -- 같은 월드에서 스크립트가 교체되면 기존 석관 목록과 경과 시간을 승계. 추적 중인 망령과 사체를 지하로 다시 옮기는 현상 방지
    local Resume = World.OssuaryRiseResume
    if Resume then
        Wraiths, Elapsed, Finished = Resume.Wraiths, Resume.Elapsed, Resume.Finished
        World.OssuaryRiseResume = nil
        return
    end
    Wraiths = {}
    Elapsed = nil
    Finished = false

    -- 에디터에서 지정한 도착 위치 보존과 지하 은폐
    -- 안쪽 8자리와 바깥쪽 16자리를 모두 사용할 수 있도록 01~24번까지 검색. 맵에 배치되어 메시가 있는 망령만 등장 목록에 등록
    for Index = 1, 24 do
        local Wraith = World.FindActor(string.format("OssuaryWraith%02d", Index))
        local Mesh = Wraith and Wraith:GetSkeletalMeshComponent()
        if Mesh then
            local Grave = Wraith:GetActorLocation()
            local Depth = 1.85 * math.abs(Wraith:GetActorTransform().Scale.z) + 0.06
            Mesh:SetHiddenInGame(true)
            Wraith:SetActorLocation(Grave - Vector.new(0, 0, math.max(4, Depth)))
            table.insert(Wraiths, {
                Actor = Wraith,
                -- 전투 스크립트가 같은 액터의 사망을 확정했는지 조회하는 키
                Id = Wraith.UUID,
                Mesh = Mesh,
                Grave = Grave,
                Depth = Depth,
                Delay = (Index - 1) * Stagger
            })
        end
    end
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
        -- 등장 완료 전에 GAS가 사망을 확정한 망령은 마지막 위치 유지. 다음 상승 틱이 사망 모션의 위치·가시성을 덮어쓰는 현상 방지
        local Combat = World.OssuaryCombat and World.OssuaryCombat[Wraith.Id]
        if Combat and Combat.State == "Dead" then
            Wraith.Done = true
        end
        if not Wraith.Done and Wraith.Actor:IsValid() and Wraith.Mesh:IsValid() then
            local T = (Elapsed - Wraith.Delay) / RiseTime
            if T >= 0 then
                T = math.min(T, 1)
                local Rise = T * T * (3 - 2 * T)
                Wraith.Actor:SetActorLocation(Wraith.Grave - Vector.new(0, 0, (1 - Rise) * Wraith.Depth))
                if not Wraith.Visible then
                    -- 각 망령의 노출 시점에 등장 모션 시작, 이후 대기 루프 전환은 애니메이션 그래프에서 담당
                    Wraith.Mesh:SetAnimGraphBool("Rising", true)
                    Wraith.Mesh:SetHiddenInGame(false)
                    Wraith.Visible = true
                end
                Wraith.Done = T == 1
            end
            if not Wraith.Done then Pending = true end
        end
    end

    Finished = not Pending
end

function EndPlay(Reloading)
    if Reloading then
        -- Lua 인스턴스만 교체되므로 현재 상승 진행도 보관. 실제 월드 종료에서만 아래 석관 위치 복원 실행
        World.OssuaryRiseResume = { Wraiths = Wraiths, Elapsed = Elapsed, Finished = Finished }
        return
    end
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
