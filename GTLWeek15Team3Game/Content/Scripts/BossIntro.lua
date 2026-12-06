-- Boss intro presentation: letterbox, fades and subtitles, the stand-ins' poses, and hiding the real Hunter and boss
-- while the cutscene plays. Set dressing, cameras, lights and keyed props come from Scripts/GenerateBossIntro.js.
local Sequence = "BossIntro"
local AspectRatio = 2.39

-- Shared with the generator: door stage origin, the Hunter's marks and the boss walk.
local DoorStage = { x = -70, y = 0 }
local HunterDoor, HunterArena = { -0.32, 0.0 }, { -3.0, 0.0 }
local BossFrom, BossTo, BossWalk = 11.37, 6.0, { 13.0, 21.67 }
local BossZ = 0.005880236625671387
local BossStride = 1.79 / 1.7333    -- Malenia_Rig_Walk_Foward: metres of travel per clip second
local HunterStride = 4.31           -- plw_LongSword_100_004 at rate 1 (GA_HunterStance)
local WalkStart, WalkSpeed = 4.3, 1.8
local PushSlide = 0.18              -- the Hunter's half step into the door while the leaves give

-- Voice track (Scripts/MixBossIntro.js) starts with the sequence; each line spans its clip's speech. The first line
-- is voice-over on the establishing shot, the rest play once she has stopped on her mark.
local Soundtrack = "Audio/BossIntro/BossIntro.wav"
local Subtitles = {
    { 11.2, 12.95, "…긴 꿈을 꾸었다." },
    { 13.95, 18.65, "몸은 금빛을 잃고, 피는 부패하니." },
    { 19.0, 22.65, "수만의 시체를 쌓아올리며, 단 한 명을 기다린다." },
    { 23.25, 25.5, "…귀공도, 알도록 하라." },
    { 25.85, 30.05, "미켈라의 칼날, 말레니아를." },
    { 30.35, 32.95, "패배를 모르는 싸움을." },
}

local Playing, ReturnFade, Snapped, LastTime = false, nil, false, 0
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

-- 대역 Hunter는 클립만 샘플링해 무기가 없음. 플레이어와 같은 소켓(태도는 왼손, 칼집은 등)에 소품을 매 프레임 배치하고,
-- 대역이 숨겨진 동안에는 소품도 무대 밖에 둠
local Props, MeshVisible = {}, {}
local function SpawnProps(Actor, Mesh, Name)
    if not Mesh then return end
    local Start = Transform.new()
    Start.Location = Vector.new(0, 0, -80)
    local Sword = World.SpawnStaticMesh(Name .. "_Sword", "LocalHunter/LS_Swd015.masset", Start, false)
    local Saya = World.SpawnStaticMesh(Name .. "_Saya", "LocalHunter/LS_Saya015.masset", Start, false)
    if Sword and Saya then table.insert(Props, { Mesh, Sword, Saya }) end
end

local function UpdateProps()
    for _, Set in ipairs(Props) do
        local Sword, Saya
        if MeshVisible[Set[1]] then Sword, Saya = Set[1]:GetHunterStanceProps() end
        if not Sword then
            Sword = Transform.new()
            Sword.Location = Vector.new(0, 0, -80)
            Saya = Sword
        end
        Set[2]:SetActorTransform(Sword)
        Set[3]:SetActorTransform(Saya)
    end
end

local function Park(Actor, Mesh)
    if Actor then
        Mesh:SetHiddenInGame(true)
        MeshVisible[Mesh] = false
        Place(Actor, 0, 0, -80, 0)
    end
end

local function Show(Mesh, Visible)
    if Mesh then
        Mesh:SetHiddenInGame(not Visible)
        MeshVisible[Mesh] = Visible
    end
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

-- Cut 1, timed against the generator's doorKeys: palms on the leaves, brace, the latch gives with a lurch at 1.78 s,
-- a long drive that straightens the arms and takes a half step while the leaves creep to ~18 degrees, then the doors
-- run on their own weight, the arms drop, the head lifts toward the light and he jogs through.
local function Bump(Time, From, Peak, To)
    if Time <= From or Time >= To then return 0 end
    if Time < Peak then return Smooth((Time - From) / (Peak - From)) end
    return 1 - Smooth((Time - Peak) / (To - Peak))
end

local function AnimateDoor(Time)
    if Time < WalkStart then
        Show(HunterWalkMesh, false)
        Show(HunterIdleMesh, true)
        local Reach = Ramp(Time, 0.2, 1.0)
        local Brace = Ramp(Time, 0.9, 1.7)
        local Drive = Ramp(Time, 2.15, 3.1)
        local Release = Ramp(Time, 3.15, 3.9)
        local Lurch = Bump(Time, 1.7, 1.82, 2.15)
        local Hold = Reach * (1 - Release)
        local Strain = (Brace * (1 - Release)) * (0.7 + 0.3 * Drive) + 0.6 * Lurch
        local Slide = PushSlide * Drive + 0.05 * Lurch
        Place(HunterIdle, DoorStage.x + HunterDoor[1] + Slide, DoorStage.y + HunterDoor[2], 0, -90)
        HunterIdleMesh:SampleInPlaceAnimation(Time * 0.7, "Cog", {}, {   -- {} not nil: a nil Targets drops the Rotations argument in the binding
            { Bone = "Spine_00", Pitch = -8 * Strain - 6 * Drive * (1 - Release) },
            { Bone = "Spine_01", Pitch = -5 * Strain - 4 * Drive * (1 - Release) },
            { Bone = "R_Arm_01", Pitch = (62 + 18 * Drive) * Hold, Yaw = (-8 + 6 * Drive) * Hold },
            { Bone = "R_Arm_02", Pitch = (20 - 14 * Drive) * Hold },
            { Bone = "L_Arm_01", Pitch = (50 + 18 * Drive) * Hold, Yaw = (10 - 6 * Drive) * Hold },
            { Bone = "L_Arm_02", Pitch = (14 - 10 * Drive) * Hold },
            { Bone = "Head_00", Pitch = -6 * Strain * (1 - Release) + 8 * Ramp(Time, 3.4, 4.2) },   -- +Pitch looks up
        })
        return
    end
    Show(HunterIdleMesh, false)
    Show(HunterWalkMesh, true)
    local Elapsed = Time - WalkStart
    -- Ease into the pace over the first 0.5 s.
    local Distance = Elapsed < 0.5 and WalkSpeed * Elapsed * Elapsed or WalkSpeed * (Elapsed - 0.25)
    Place(HunterWalk, DoorStage.x + HunterDoor[1] + PushSlide + Distance, DoorStage.y + HunterDoor[2], 0, -90)
    HunterWalkMesh:SampleInPlaceAnimation(0.25 + Distance / HunterStride, "Cog")
end

-- Cut 2: standing at the arena mark, breathing, the head lifting toward the vault.
local function AnimateArena(Time)
    Show(HunterWalkMesh, false)
    Show(HunterIdleMesh, true)
    Place(HunterIdle, HunterArena[1], HunterArena[2], 0, -90)
    local Look = Ramp(Time, 8.0, 10.5)
    HunterIdleMesh:SampleInPlaceAnimation(Time - 7, "Cog", {}, {   -- {} not nil: a nil Targets drops the Rotations argument in the binding
        { Bone = "Neck_00", Pitch = 5 * Look },
        { Bone = "Head_00", Pitch = 9 * Look, Yaw = 4 * Look },
    })
end

-- Cut 3: the boss walks out of the mist and stops on her mark; travel drives the clip so the feet stay planted.
local function AnimateBoss(Time, DeltaTime)
    Show(HunterIdleMesh, false)
    Show(HunterWalkMesh, false)
    Show(BossMesh, true)
    local Distance = BossDistance(Time)
    local X = BossFrom - Distance
    Place(Boss, X, 0, BossZ, 90)
    -- Once she stops, the held walk frame breathes and the head settles while she speaks (component-space degrees, kept small).
    local Still = Ramp(Time, BossWalk[2] - 0.4, BossWalk[2] + 1.0)
    local Breath = math.sin((Time - BossWalk[2]) * 2 * math.pi / 3.4) * Still
    local PoseApplied = BossMesh:SampleInPlaceAnimation(Distance / BossStride, "Malenia_Rig", {}, {
        { Bone = "Spine1", Pitch = 0.8 * Breath },
        { Bone = "Spine2", Pitch = 1.2 * Breath },
        { Bone = "Neck", Pitch = -0.6 * Breath },
        { Bone = "Head", Pitch = 2.5 * Ramp(Time, 25.6, 26.6) * Still, Yaw = 1.5 * math.sin(Time * 0.7) * Still },
    })
    if PoseApplied then BossMesh:TickClothing(DeltaTime) end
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
    elseif Time >= 33.35 then
        Fade = Smooth((Time - 33.35) / 0.6)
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
    if BossMesh then BossMesh:SetAutomaticClothTickEnabled(false) end
    BossCameraActor = World.FindActor("BossIntro_03_BossReveal")
    BossCamera = BossCameraActor and BossCameraActor:GetCameraComponent()
    SpawnProps(HunterIdle, HunterIdleMesh, "BossIntro_HunterIdle")
    SpawnProps(HunterWalk, HunterWalkMesh, "BossIntro_HunterWalk")
end

local function Finish()
    Park(HunterIdle, HunterIdleMesh)
    Park(HunterWalk, HunterWalkMesh)
    Park(Boss, BossMesh)
    HideReal(false)
    UpdateProps()
    if UI.SetCinematicSubtitle then UI.SetCinematicSubtitle("", 0) end
end

-- 인트로가 끝나면(또는 이미 본 인트로라 건너뛰면) 숨겨 둔 대역과 소품을 지움. 숨겨도 애니메이션이
-- 계속 돌아 전투 중 프레임을 약 3.5ms 잡아먹음. 꽃잎·먼지 파티클은 전투 분위기용으로 남김. 시퀀스가 바인딩을 놓은 뒤(페이즈가 바뀐 뒤)에만 지움
local CleanupPhases = { StartingCombat = true, Combat = true, Defeated = true, VictoryCinematic = true, Cleared = true }
local CleanedUp = false
local function Cleanup()
    CleanedUp = true
    for _, Set in ipairs(Props) do
        World.DestroyActor(Set[2])
        World.DestroyActor(Set[3])
    end
    Props, MeshVisible = {}, {}
    for _, Name in ipairs({ "BossIntro_HunterIdle", "BossIntro_HunterWalk", "BossIntro_Malenia" }) do
        local Actor = World.FindActor(Name)
        if Actor then World.DestroyActor(Actor) end
    end
    HunterIdle, HunterIdleMesh, HunterWalk, HunterWalkMesh, Boss, BossMesh = nil, nil, nil, nil, nil, nil
end

function Tick(DeltaTime)
    local Phase = World.GetProjectPhase()
    if not CleanedUp and not Playing and CleanupPhases[Phase] then Cleanup() end
    local Time = Phase == Sequence and World.GetSequencePlaybackTime(Sequence)
    if Time then
        if not Playing then
            Playing, ReturnFade, Snapped = true, nil, false
            HideReal(true)
            local Ok, Started = pcall(Audio.PlayMusic, Soundtrack, 1, false, Time)
            if not Ok or not Started then print("[BossIntro] Failed to play " .. Soundtrack) end
        end
        LastTime = Time
        if not Snapped then SnapPawn() end
        if World.SkipBossIntro() then
            World.SetSessionValue("Ossuary.BossIntroSeen", "1")
            Playing = false
            Audio.StopMusic()
            Finish()
            UI.SetCinematicOverlay(0, 0)
            return
        end
        if HunterIdle and HunterWalk and Boss then
            if Time < 7 then AnimateDoor(Time)
            elseif Time < 13 then AnimateArena(Time)
            else AnimateBoss(Time, DeltaTime) end
        end
        UpdateOverlay(Time)
        UpdateProps()   -- 이번 프레임 포즈를 적용한 뒤 배치
    elseif Playing then
        Playing = false
        -- The track ends on its own; stop it only when the intro was cut short, and never once combat has begun,
        -- because BossArenaEntry.lua may already have started the boss theme on the shared music channel.
        if LastTime < 33.0 and World.GetProjectPhase() ~= "Combat" then Audio.StopMusic() end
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
    if Playing then
        Audio.StopMusic()
        Finish()
    end
    if Playing or ReturnFade then UI.SetCinematicOverlay(0, 0) end
end
