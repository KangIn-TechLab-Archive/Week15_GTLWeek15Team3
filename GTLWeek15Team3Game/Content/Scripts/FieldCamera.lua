local FollowOffset
local ActivePawnId

local function UpdateCamera()
    local Pawn = World.GetPlayerPawn()
    if not Actor:IsValid() or not Pawn or not Pawn:IsValid() then
        ActivePawnId = nil
        return
    end

    local PlayerLocation = Pawn:GetActorLocation()
    if not FollowOffset then
        -- 맵의 카메라 거리와 회전을 기준으로 폰 중심을 광축에 정렬
        local Camera = Actor:GetActorTransform()
        local Distance = (Camera.Location - PlayerLocation):Length()
        FollowOffset = Camera.Rotation:RotateVector(Vector.new(-Distance, 0, 0))
    end

    if ActivePawnId ~= Pawn.UUID then
        if not World.SetActiveCamera(Actor) then
            return
        end
        ActivePawnId = Pawn.UUID
    end

    Actor:SetActorLocation(PlayerLocation + FollowOffset)
end

function BeginPlay()
    UpdateCamera()
end

function Tick()
    UpdateCamera()
end
