-- Boss intro presentation: letterbox, fades and subtitles, the stand-ins' poses, and hiding the real Hunter and boss
-- while the cutscene plays. Set dressing, cameras, lights and keyed props come from Scripts/GenerateBossIntro.js.
local Sequence = "BossIntro"
local AspectRatio = 2.39

-- Shared with the generator: door stage origin, the Hunter's marks and the boss walk.
local DoorStage = { x = -70, y = 0 }
local HunterDoor, HunterArena = { -1.05, -0.3 }, { -3.0, 0.0 }
local BossFrom, BossTo, BossWalk = 11.37, 6.0, { 13.0, 21.67 }
local BossZ = 0.005880236625671387
local BossStride = 1.79 / 1.7333    -- Malenia_Rig_Walk_Foward: metres of travel per clip second
local HunterStride = 4.31           -- plw_LongSword_100_004 at rate 1 (GA_HunterStance)
local WalkStart, WalkSpeed = 4.55, 1.8

local Subtitles = {
    { 14.1, 16.1, "…긴 꿈을 꾸었다." },
    { 16.2, 18.3, "몸은 금빛을 잃고, 피는 부패하니." },
    { 18.4, 20.6, "수만의 시체를 쌓아올리며, 기다린다." },
    { 20.8, 22.5, "…귀공도, 알도록 하라." },
    { 22.6, 24.3, "미켈라의 칼날, 말레니아를." },
    { 24.4, 26.3, "패배를 모르는 싸움을." },
}

local Playing, ReturnFade, Snapped = false, nil, false
local HunterIdle, HunterIdleMesh, HunterWalk, HunterWalkMesh, Boss, BossMesh, BossCameraActor, BossCamera
local RealHidden = {}

local function Clamp(Value, Low, High) return math.max(Low, math.min(High, Value)) end
local function Smooth(Value)
    local T = Clamp(Value, 0, 1)
    return T * T * (3 - 2 * T)
end
local function Ramp(Time, From, To) return Smooth((Time - From) / (To - From)) end

local function Place(Actor, X, Y, Z, Yaw)
    local Pose = Actor:GetActorTransform()
    Pose.Location = Vector.new(X, Y, Z)
    Pose:SetRotator(Rotator.new(0, Yaw, 0))
    Actor:SetActorTransform(Pose)
end

local function Park(Actor, Mesh)
    if Actor then
        Mesh:SetHiddenInGame(true)
        Place(Actor, 0, 0, -80, 0)
    end
end

local function Show(Mesh, Visible)
    if Mesh then Mesh:SetHiddenInGame(not Visible) end
end

-- Constant pace, then a gentle stop over the last quarter (matches the generator's bossX).
local function BossDistance(Time)
    local U = Clamp((Time - BossWalk[1]) / (BossWalk[2] - BossWalk[1]), 0, 1)
    local S
    if U < 0.75 then S = U / 0.875
    else S = (0.75 + (U - 0.75) * (2 - (U - 0.75) / 0.25) / 2) / 0.875 end
    return (BossFrom - BossTo) * S
end

local function HideReal(Hidden)
    if Hidden then
        RealHidden = {}
        local Pawn = World.GetPlayerPawn()
        if Pawn then
            for _, Name in ipairs({ "LS_Swd015", "LS_Saya015" }) do
                local Prop = Pawn:GetComponentByName(Name)
                if Prop then table.insert(RealHidden, { Prop, Name }) end
            end
            local Mesh = Pawn:GetSkeletalMeshComponent()
            if Mesh then table.insert(RealHidden, { Mesh }) end
        end
        local RealBoss = World.FindActor("Malenia")
        local RealBossMesh = RealBoss and RealBoss:GetSkeletalMeshComponent()
        if RealBossMesh then table.insert(RealHidden, { RealBossMesh }) end
        for _, Entry in ipairs(RealHidden) do Entry[1]:SetHiddenInGame(true) end
        return
    end
    local Pawn = World.GetPlayerPawn()
    local State = Pawn and Pawn.GetHunterHUDState and Pawn:GetHunterHUDState()
    for _, Entry in ipairs(RealHidden) do
        if Entry[1]:IsValid() then
            Entry[1]:SetHiddenInGame(Entry[2] == "LS_Saya015" and State ~= nil and State.Hammer)
        end
    end
    RealHidden = {}
end

-- The real Hunter takes the stand-in's arena mark so the fight starts where cut 2 left him.
local function SnapPawn()
    local Pawn = World.GetPlayerPawn()
    if not Pawn then return end
    local Pose = Pawn:GetActorTransform()
    Pose.Location = Vector.new(HunterArena[1], HunterArena[2], Pose.Location.z)
    Pose:SetRotator(Rotator.new(0, 0, 0))
    Snapped = Pawn:SetActorTransform(Pose)
end

-- Cut 1: hands on the doors while they swing, then a slow jog through the gap into the light.
local function AnimateDoor(Time)
    if Time < WalkStart then
        Show(HunterWalkMesh, false)
        Show(HunterIdleMesh, true)
        Place(HunterIdle, DoorStage.x + HunterDoor[1], DoorStage.y + HunterDoor[2], 0, -90)
        local Push = Ramp(Time, 0.5, 1.4) * (1 - Ramp(Time, 4.1, 4.5))
        local Strain = Push * (0.6 + 0.4 * Ramp(Time, 1.4, 2.6))
        HunterIdleMesh:SampleInPlaceAnimation(Time * 0.7, "Cog", nil, {
            { Bone = "Spine_00", Pitch = -9 * Strain },
            { Bone = "Spine_01", Pitch = -6 * Strain },
            { Bone = "R_Arm_01", Pitch = 62 * Push, Yaw = -8 * Push },
            { Bone = "R_Arm_02", Pitch = 18 * Push },
            { Bone = "L_Arm_01", Pitch = 48 * Push, Yaw = 10 * Push },
            { Bone = "Head_00", Pitch = 6 * Strain },
        })
        return
    end
    Show(HunterIdleMesh, false)
    Show(HunterWalkMesh, true)
    local Elapsed = Time - WalkStart
    -- Ease into the pace over the first 0.5 s.
    local Distance = Elapsed < 0.5 and WalkSpeed * Elapsed * Elapsed or WalkSpeed * (Elapsed - 0.25)
    Place(HunterWalk, DoorStage.x + HunterDoor[1] + Distance, DoorStage.y + HunterDoor[2] * (1 - Ramp(Elapsed, 0, 1.2)), 0, -90)
    HunterWalkMesh:SampleInPlaceAnimation(0.25 + Distance / HunterStride, "Cog")
end

-- Cut 2: standing at the arena mark, breathing, the head lifting toward the vault.
local function AnimateArena(Time)
    Show(HunterWalkMesh, false)
    Show(HunterIdleMesh, true)
    Place(HunterIdle, HunterArena[1], HunterArena[2], 0, -90)
    local Look = Ramp(Time, 8.0, 10.5)
    HunterIdleMesh:SampleInPlaceAnimation(Time - 7, "Cog", nil, {
        { Bone = "Neck_00", Pitch = 5 * Look },
        { Bone = "Head_00", Pitch = 9 * Look, Yaw = 4 * Look },
    })
end

-- Cut 3: the boss walks out of the mist and stops on her mark; travel drives the clip so the feet stay planted.
local function AnimateBoss(Time)
    Show(HunterIdleMesh, false)
    Show(HunterWalkMesh, false)
    Show(BossMesh, true)
    local Distance = BossDistance(Time)
    local X = BossFrom - Distance
    Place(Boss, X, 0, BossZ, 90)
    BossMesh:SampleInPlaceAnimation(Distance / BossStride, "Malenia_Rig")
    if BossCamera then
        local At = BossCameraActor:GetActorLocation()
        BossCamera:SetDepthOfFieldFocalDistance(math.max(0.5, math.sqrt((X - At.x) ^ 2 + At.y ^ 2 + (1.6 - At.z) ^ 2)))
    end
end

local function UpdateOverlay(Time)
    local Fade = 1 - Smooth(Time / 0.8)
    if Time >= 6.35 and Time < 7.0 then
        Fade = Smooth((Time - 6.35) / 0.65)
    elseif Time >= 7.0 and Time < 7.7 then
        Fade = 1 - Smooth((Time - 7.0) / 0.7)
    elseif Time >= 12.7 and Time < 13.0 then
        Fade = Smooth((Time - 12.7) / 0.3)
    elseif Time >= 13.0 and Time < 13.6 then
        Fade = 1 - Smooth((Time - 13.0) / 0.6)
    elseif Time >= 26.35 then
        Fade = Smooth((Time - 26.35) / 0.6)
    end
    UI.SetCinematicOverlay(AspectRatio, Fade)

    local Text, Opacity = "", 0
    for _, Line in ipairs(Subtitles) do
        if Time >= Line[1] and Time < Line[2] then
            Text = Line[3]
            Opacity = math.min(Ramp(Time, Line[1], Line[1] + 0.35), 1 - Ramp(Time, Line[2] - 0.35, Line[2]))
            break
        end
    end
    if UI.SetCinematicSubtitle then UI.SetCinematicSubtitle(Text, Opacity) end
end

local function FindMesh(Name)
    local Character = World.FindActor(Name)
    return Character, Character and Character:GetSkeletalMeshComponent()
end

function BeginPlay()
    HunterIdle, HunterIdleMesh = FindMesh("BossIntro_HunterIdle")
    HunterWalk, HunterWalkMesh = FindMesh("BossIntro_HunterWalk")
    Boss, BossMesh = FindMesh("BossIntro_Malenia")
    BossCameraActor = World.FindActor("BossIntro_03_BossReveal")
    BossCamera = BossCameraActor and BossCameraActor:GetCameraComponent()
end

local function Finish()
    Park(HunterIdle, HunterIdleMesh)
    Park(HunterWalk, HunterWalkMesh)
    Park(Boss, BossMesh)
    HideReal(false)
    if UI.SetCinematicSubtitle then UI.SetCinematicSubtitle("", 0) end
end

function Tick(DeltaTime)
    local Time = World.GetProjectPhase() == Sequence and World.GetSequencePlaybackTime(Sequence)
    if Time then
        if not Playing then
            Playing, ReturnFade, Snapped = true, nil, false
            HideReal(true)
        end
        if not Snapped then SnapPawn() end
        if World.SkipBossIntro() then
            World.SetSessionValue("Ossuary.BossIntroSeen", "1")
            Playing = false
            Finish()
            UI.SetCinematicOverlay(0, 0)
            return
        end
        if HunterIdle and HunterWalk and Boss then
            if Time < 7 then AnimateDoor(Time)
            elseif Time < 13 then AnimateArena(Time)
            else AnimateBoss(Time) end
        end
        UpdateOverlay(Time)
    elseif Playing then
        Playing = false
        Finish()
        ReturnFade = 1
        UI.SetCinematicOverlay(0, ReturnFade)
    elseif ReturnFade then
        ReturnFade = math.max(0, ReturnFade - DeltaTime / 0.5)
        UI.SetCinematicOverlay(0, ReturnFade)
        if ReturnFade == 0 then ReturnFade = nil end
    end
end

function EndPlay()
    if Playing then Finish() end
    if Playing or ReturnFade then UI.SetCinematicOverlay(0, 0) end
end
