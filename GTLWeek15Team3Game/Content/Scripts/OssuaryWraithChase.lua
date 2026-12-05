-- 석관에서 일어난 망령마다 BT가 실행하는 추적 스크립트. 이 인스턴스가 목표 자리를 선택하고 경로 추적 컴포넌트가 보행 입력을 생성
local InnerCount, OuterCount = 8, 16
local InnerRadius, OuterRadius = 1.60, 3.10
local FullTurn = 2 * math.pi
local CheckPeriod, RepathDistance = 0.42, 0.40
-- 필드의 보행 단차 0.45m 우선. 그 범위에 바닥이 없을 때만 일반 점프 정점(약 1.2m)을 포함하는 발아래 2.5m 탐색
local StepHeight, JumpFloorDepth = 0.45, 2.5
-- Agents는 월드에서 공유하는 예약 목록, Agent는 이 망령의 표적 UUID·포위 자리·대기 자리를 담는 항목
local Capsule, Path, Agents, Agent, AgentIndex, Side
local Approach, TimeToCheck, Failures, StalledChecks
local LastTarget, LastPosition, RetryOrigin, Rejected

local function StopChase()
    -- 표적 교체와 BT 중단에서 공통 사용. 다음 경로 요청 전까지 이전 Pawn 방향으로 미끄러지지 않도록 대기 입력과 속도까지 즉시 정지
    if Path and Path:IsValid() then
        Path:CancelPathMove(true)
    end
    Agent.TargetId, Agent.Slot, Agent.WaitSlot = nil, nil, nil
    Approach = "NeedsPath"
    Failures, StalledChecks = 0, 0
    LastTarget, LastPosition, RetryOrigin = nil, nil, nil
    Rejected = {}
end

local function SlotAngle(Slot)
    if Slot <= InnerCount then
        return (Slot - 1) * FullTurn / InnerCount
    end
    -- 바깥줄을 반 칸 돌려 안쪽 망령의 등 뒤에 겹치는 배치 방지
    return (Slot - InnerCount - 0.5) * FullTurn / OuterCount
end

local function ReachablePoint(Foot, Angle, Radius)
    -- 필드의 최대 보행 경사 45도에서는 슬롯 반경만큼 높이가 달라질 수 있으므로, 계단 위·아래의 각 슬롯을 자기 XY에서 투영
    local Goal = Foot + Vector.new(Radius * math.cos(Angle), Radius * math.sin(Angle), 0)
    local Point = World.ProjectPointToNavigation(Goal, Radius)
    if Point and (Point.x - Goal.x) ^ 2 + (Point.y - Goal.y) ^ 2 < 0.38 ^ 2 then
        -- 벽 모서리로 밀린 후보는 위의 수평 오차로 제외하고, 별도 단이나 끊긴 표면은 플레이어 발밑과의 경로 연결로 제외
        return World.FindReachableNavigationPoint(Foot, Point)
    end
end

local function FindWaitingPoint(Foot, Bearing)
    -- 벽에 묻힌 정규 슬롯의 소유자만 광장 쪽 대기선 사용. 같은 지점에 둘 이상 정지하는 현상 방지
    local Occupied = {}
    for _, Peer in pairs(Agents) do
        if Peer ~= Agent and Peer.TargetId == Agent.TargetId and Peer.WaitSlot then
            Occupied[Peer.WaitSlot] = true
        end
    end
    local Count = InnerCount + OuterCount
    local First = math.floor(Bearing * Count / FullTurn + 0.5)
    -- 현재 진입 방향에 가장 가까운 후보부터 좌우 번갈아 탐색. 정규 슬롯 예약을 유지한 채 바깥 대기선 자리만 별도 예약
    for Index = 0, Count - 1 do
        local Shift = math.ceil(Index / 2) * (Index % 2 == 0 and -Side or Side)
        local Slot = (First + Shift) % Count
        if not Occupied[Slot] then
            local Goal = ReachablePoint(Foot, Slot * FullTurn / Count, OuterRadius + 1.1)
            if Goal then
                Agent.WaitSlot = Slot
                return Goal
            end
        end
    end
end

local function SelectSlot(Bearing, Retry, InnerOnly)
    local Occupied = {}
    for _, Peer in pairs(Agents) do
        if Peer ~= Agent and Peer.TargetId == Agent.TargetId and Peer.Slot ~= nil then
            Occupied[Peer.Slot] = true
        end
    end
    -- 안쪽 줄에 유효한 빈자리가 있으면 바깥 줄 탐색 종료. 같은 플레이어를 추적하는 다른 망령의 예약을 기준으로 후보 비교
    local Best, BestGap, BestTurn
    for Slot = 1, InnerOnly and InnerCount or InnerCount + OuterCount do
        local Outer = Slot > InnerCount
        if Slot == InnerCount + 1 and Best then
            break
        end
        if not Occupied[Slot] and not Rejected[Slot] and (not Retry or Slot ~= Agent.Slot) then
            local Size = Outer and OuterCount or InnerCount
            -- 같은 줄의 가장 가까운 이웃까지 몇 칸이 비었는지 계산. 첫 칸과 마지막 칸도 원 위에서는 이웃이므로 짧은 쪽 간격 사용
            local Gap = Size
            for Taken in pairs(Occupied) do
                if (Taken > InnerCount) == Outer then
                    local Distance = math.abs(Slot - Taken)
                    Gap = math.min(Gap, Distance, Size - Distance)
                end
            end
            local Turn = math.abs((SlotAngle(Slot) - Bearing + math.pi) % FullTurn - math.pi)
            -- 이웃과의 최소 간격이 가장 큰 자리 우선. 간격이 같으면 현재 진입 방향에서 덜 돌아가는 자리 선택
            if not Best or Gap > BestGap or (Gap == BestGap and Turn < BestTurn) then
                Best, BestGap, BestTurn = Slot, Gap, Turn
            end
        end
    end
    -- 빈 후보가 없으면 기존 예약 유지. 아직 자리가 없는 망령은 다음 목표 검사 때 다시 시도
    Agent.Slot = Best or Agent.Slot
end

local function ChangeApproach(NextApproach)
    -- 같은 표적 위치에서 막힌 슬롯을 즉시 다시 고르는 순환 방지. 기존 경로 해제 후 다음 후보를 예약하고 접근 상태 갱신
    Path:CancelPathMove()
    Rejected[Agent.Slot] = true
    SelectSlot(SlotAngle(Agent.Slot) + Side * FullTurn / InnerCount, true)
    Approach = NextApproach
    Failures = Failures + 1
    LastTarget, LastPosition, StalledChecks = nil, nil, 0
end

local function UpdateGoal(Pawn)
    local Position = Actor:GetActorLocation()
    local Feet = Pawn:GetActorLocation()
    local PlayerCapsule = Pawn:GetComponentByClass("UCapsuleComponent")
    if PlayerCapsule then
        local Min = PlayerCapsule:GetWorldBounds()
        Feet.z = Min.z
    end
    -- 서 있거나 계단을 걷는 동안에는 현재 발에 가장 가까운 보행면 우선. 점프 중에는 같은 XY 아래의 바닥을 포위 중심으로 사용
    local Foot = World.ProjectPointToNavigation(Feet, StepHeight)
    if not Foot then
        local HalfDepth = JumpFloorDepth * 0.5
        Foot = World.ProjectPointToNavigation(Feet - Vector.new(0, 0, HalfDepth), HalfDepth)
        -- 허공이나 내비메시 밖에서 잠시 표적을 잃어도 이전 경로와 슬롯을 유지하고, 다음 검사 주기에 다시 투영
        if not Foot then return end
    end
    local Offset = Position - Foot
    local Bearing = math.atan2(Offset.y, Offset.x)
    -- 첫 경로 실패 뒤 기록한 표적 위치에서 플레이어가 0.40m 이상 이동하면, 달라진 포위 원에서 실패했던 자리도 재검사
    if RetryOrigin and (Foot - RetryOrigin):LengthSquared() >= RepathDistance * RepathDistance then
        Failures, RetryOrigin, Rejected = 0, nil, {}
    end
    if Agent.Slot == nil then
        SelectSlot(Bearing, false)
        if Agent.Slot == nil then
            return
        end
    elseif Agent.Slot > InnerCount and Failures == 0 then
        -- 벽에서 광장으로 돌아오거나 앞줄이 비면 바깥줄 한 기가 빈 안쪽 자리로 이동
        SelectSlot(Bearing, false, true)
        if Agent.Slot <= InnerCount then
            LastTarget = nil
        end
    end

    if Failures > 0 then
        RetryOrigin = RetryOrigin or Foot
    end

    -- 이동 상태에서 연속 두 검사 구간의 실제 변위가 각각 0.07m 미만이면 정체 판정. 경로 요청은 성공해도 앞줄에 가로막히는 경우 처리
    local Moving = Approach == "Following" or Approach == "Circling" or Approach == "Sidestepping"
    if Moving and LastPosition and (Position - LastPosition):LengthSquared() < 0.07 * 0.07 then
        StalledChecks = StalledChecks + 1
        if StalledChecks >= 2 then
            ChangeApproach("NeedsSidestep")
        end
    else
        StalledChecks = 0
    end
    LastPosition = Position
    -- 옆걸음 경유 중에는 해당 경로를 끝까지 유지. 마지막 요청 때의 플레이어 발 위치와 0.40m 미만 차이면 기존 경로 재사용
    if Agent.Slot == nil or Approach == "Sidestepping" or
        (LastTarget and (Foot - LastTarget):LengthSquared() < RepathDistance * RepathDistance) then
        return
    end

    local Goal, NextApproach
    local Sidestep = Approach == "NeedsSidestep"
    if Sidestep then
        -- 앞줄에 막힌 망령은 플레이어를 중심으로 접선 방향 1m 우회
        local Ground = Capsule:GetWorldBounds()
        Goal = Vector.new(Position.x - Side * math.sin(Bearing), Position.y + Side * math.cos(Bearing), Ground.z)
        NextApproach = "Sidestepping"
    else
        local Angle = SlotAngle(Agent.Slot)
        local Radius = Agent.Slot <= InnerCount and InnerRadius or OuterRadius
        local Turn = (Angle - Bearing + math.pi) % FullTurn - math.pi
        NextApproach = "Following"
        Goal = ReachablePoint(Foot, Angle, Radius)
        if not Goal then
            local PreviousSlot = Agent.Slot
            ChangeApproach("NeedsPath")
            if Agent.Slot ~= PreviousSlot then
                return
            end
            Goal = FindWaitingPoint(Foot, Bearing)
            if not Goal then
                return
            end
        else
            Agent.WaitSlot = nil
            -- 막힌 이력이 없고 자리까지 55도 넘게 돌아야 하면 바깥쪽 45도 경유점을 먼저 탐색. 앞줄을 가로지르는 동선 감소
            if Failures == 0 and math.abs(Turn) > math.rad(55) then
                local ArcAngle = Bearing + (Turn > 0 and 1 or -1) * math.rad(45)
                local Waypoint = ReachablePoint(Foot, ArcAngle, Radius + 0.95)
                if Waypoint then
                    Goal, NextApproach = Waypoint, "Circling"
                end
            end
        end
    end
    if Path:RequestPathMove(Goal) then
        Approach = NextApproach
        LastTarget = Foot
    else
        ChangeApproach("NeedsPath")
    end
end

function BeginPlay()
    Capsule = Actor:GetComponentByClass("UCapsuleComponent")
    Path = Actor:GetComponentByClass("UPathFollowingComponent")
    World.OssuaryWraithAgents = World.OssuaryWraithAgents or {}
    Agents = World.OssuaryWraithAgents
    -- 액터 이름에 의존하지 않도록 종료한 망령의 번호부터 재사용
    AgentIndex = 0
    while Agents[AgentIndex] do
        AgentIndex = AgentIndex + 1
    end
    -- 포위 자리는 등록 순서로 관리하고, 같은 액터의 전투 상태는 UUID로 조회
    Agent, Rejected = { Id = Actor.UUID }, {}
    Agents[AgentIndex] = Agent
    -- 등록 순서의 홀짝으로 첫 우회 방향 분산. 0.42초의 목표 검사 주기를 여섯 시점으로 나눠 경로 요청 집중 완화
    Side = AgentIndex % 2 == 0 and -1 or 1
    TimeToCheck = (AgentIndex % 6) * CheckPeriod / 6
    Approach, Failures, StalledChecks = "NeedsPath", 0, 0
end

local function FacePlayer(Pawn, DeltaTime)
    local Pose = Actor:GetActorTransform()
    local Offset = Pawn:GetActorLocation() - Pose.Location
    if Offset.x * Offset.x + Offset.y * Offset.y < 0.000001 then
        return
    end
    -- 메시의 로컬 -X 정면은 배치된 액터의 +X와 일치
    local Rotation = Pose:GetRotator()
    local TargetYaw = math.deg(math.atan2(Offset.y, Offset.x))
    local DeltaYaw = (TargetYaw - Rotation.Yaw + 180) % 360 - 180
    if math.abs(DeltaYaw) < 0.1 then
        return
    end
    -- 보행 중과 같은 초당 540도로 최단 방향 선회
    local MaxStep = 540 * DeltaTime
    Rotation.Yaw = Rotation.Yaw + math.max(-MaxStep, math.min(DeltaYaw, MaxStep))
    Pose:SetRotator(Rotation)
    Actor:SetActorTransform(Pose)
end

function Tick(DeltaTime)
    TimeToCheck = TimeToCheck - DeltaTime
    local CheckDue = TimeToCheck <= 0
    if CheckDue then
        -- 프레임이 검사 시점을 지나친 만큼 다음 주기에서 차감. 긴 프레임 뒤에도 망령별 검사 시차 유지
        TimeToCheck = CheckPeriod - (-TimeToCheck % CheckPeriod)
    end

    local Pawn = World.GetPlayerPawn()
    local TargetId = Pawn and Pawn.UUID
    local Combat = World.OssuaryCombat and World.OssuaryCombat[Agent.Id]
    if TargetId ~= Agent.TargetId then
        -- 빙의 해제·교체 시 같은 프레임에 기존 경로와 남은 이동 입력 정리
        -- 이전 Pawn을 향해 예고한 공격도 함께 취소해 뒤늦은 타격 알림 무효화
        if Combat then Combat.CancelSwing() end
        StopChase()
        Agent.TargetId = TargetId
    end
    if Combat and Combat.State ~= "Ready" then
        -- 예고·회복·피격 중에는 경로 이동과 선회를 모두 보류. 복귀 시 이미 취소된 경로를 재사용하지 않도록 목표 기록 초기화
        Approach, LastTarget, LastPosition = "NeedsPath", nil, nil
        return
    end
    if Pawn and CheckDue then
        UpdateGoal(Pawn)
    end
    -- 새 목표 검사는 주기적으로, 이미 받은 경로의 보행 입력은 BT 틱마다 처리
    if Approach == "Following" or Approach == "Circling" or Approach == "Sidestepping" then
        local Status = Path:AdvancePathMove(DeltaTime)
        if Status == PathFollowingStatus.Blocked then
            ChangeApproach("NeedsSidestep")
        elseif Status ~= PathFollowingStatus.Moving then
            -- 우회 경유점에 닿으면 원래 슬롯을 다시 목표로 지정. 최종 접근이 끝나면 제자리에서 플레이어를 바라보는 Holding 상태로 전환
            if Approach == "Sidestepping" or Approach == "Circling" then
                LastTarget = nil
                Approach = "NeedsPath"
            else
                Approach = "Holding"
            end
        end
    end
    if Pawn and Approach == "Holding" then
        FacePlayer(Pawn, DeltaTime)
        -- 포위 자리에 도착해 이번 틱의 선회를 마친 뒤 공격 시도. 사거리·각도·재사용 대기 판정은 전투 Lua 담당
        if Combat then Combat.TryAttack(Pawn) end
    end
end

function EndPlay()
    if Agent then
        local Combat = World.OssuaryCombat and World.OssuaryCombat[Agent.Id]
        -- 추적 태스크만 정지해도 독립 실행 중인 전투 Lua에 남았을 수 있는 예고 취소
        if Combat then Combat.CancelSwing() end
        -- BT를 다시 시작하거나 월드를 나갈 때 다른 망령이 이 자리와 등록 번호를 즉시 재사용할 수 있도록 공유 목록에서 제거
        StopChase()
        Agents[AgentIndex] = nil
        Agent = nil
    end
end
