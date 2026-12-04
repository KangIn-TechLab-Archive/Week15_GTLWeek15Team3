-- 보스방 빙의 직후 기울어진 캡슐의 수직 정렬
function BeginPlay()
    local Pawn = World.GetPlayerPawn()
    if Pawn then
        local Pose = Pawn:GetActorTransform()
        Pose.Rotation = Quat.new(Vector.new(0, 0, 1), 0)
        Pawn:SetActorTransform(Pose)
    end
end
