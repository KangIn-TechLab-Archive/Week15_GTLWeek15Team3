-- Field intro presentation: letterbox and fades, soundtrack, fog tint per cut,
-- the Hunter's look-around in cut 5 and the stair descent in cut 6.
-- Set dressing, cameras, lights and keyed props come from Scripts/GenerateFieldIntro.js.
local Sequence = "FieldIntro"
local Soundtrack = "Audio/FieldIntro/FieldIntro.wav"
local AspectRatio = 2.39
local SoundtrackVolume = 0.8   -- 바람 소리 배경을 살짝 낮춰 내레이션이 묻히지 않게 함

-- Stair layout shared with the generator (crypt stage origin, tread run/rise, step period, first contact).
local Crypt = { x = 0, y = -760, z = 20 }
local Run, Rise, Period, FirstStep, FirstTread = 0.32, 0.18, 0.62, 18.55, 3
local Swing = 0.50
local AnkleHeight, AnkleInset, FootSpread = 0.104, 0.12, 0.11
-- Hunter run cycle (plw_LongSword_100_004): flat-foot times and Cog height over the cycle.
local RunLength = 0.8333
local RightFlat, LeftFlat = 0.33, 0.75
local CogHeights = { 0.888, 0.930, 0.956, 0.931, 0.885, 0.898, 0.938, 0.955, 0.915, 0.883, 0.884 }

-- Cut 5 head motion (degrees): turn left/right while listening, freeze on the creak, start toward the door, flinch on the slam.
local LookKeys = {
    { 13.05, 0, 2 }, { 13.45, -30, 0 }, { 13.95, -27, -1 }, { 14.40, 26, 1 }, { 14.95, 30, 2 },
    { 15.35, 4, 0 }, { 15.70, -32, -2 }, { 16.20, -29, -1 }, { 16.60, 22, 2 }, { 16.95, 27, 3 },
    { 17.18, 18, 4 }, { 17.42, 24, 1 }, { 17.47, 34, -9 }, { 17.60, 31, -7 },
}
-- Cuts 3-4: the Hunter walks in through the doorway and up the aisle, slowing to a stop where cut 5 picks him up.
-- Footfalls {time, ankle x} in nave space (door at x = -0.5, aisle along +X); odd entries are the right foot (world +Y).
local Nave = { x = 0, y = -700, z = 20 }
local WalkY, BodyBehind = -0.4, 0.10
local Falls = {}
do
    local X, T = -2.08, 7.08
    for K = 1, 9 do Falls[#Falls + 1] = { T, X }; T = T + 0.52; X = X + 0.66 end
    -- slowing down: shorter, later steps, then the trailing foot comes alongside
    for _, Step in ipairs({ { 0.56, 0.55 }, { 0.58, 0.40 }, { 0.62, -0.05 } }) do
        Falls[#Falls + 1] = { T - 0.52 + Step[1], Falls[#Falls][2] + Step[2] }; T = Falls[#Falls][1] + 0.52
    end
end
local WalkEnd = Falls[#Falls][1]
-- 내레이션 {시작 초, 음성 길이, 자막, 음성}: 컷 1 황야, 컷 2 예배당 접근, 컷 3-4 회랑, 문이 닫힌 직후(17.44 쾅) 순서
local VoiceDir = "Audio/FieldIntro/Voice/"
local Narration = {
    { 0.8, 2.70, "무지하구나, 낯선 이여", "how-ignorant-stranger.mp3" },
    { 4.4, 3.43, "붉은 향기에 매료되었구나", "entranced-by-the-scarlet-scent.mp3" },
    { 8.5, 4.71, "자신의 몸에 꽃을 피우니", "letting-the-flower-bloom-upon-your-own-flesh.mp3" },
    { 17.55, 1.98, "그것은 파멸이다", "it-is-ruin.mp3" },
}
local SubtitleHold, SubtitleFade = 0.4, 0.3
local LastNarrationTime
local Playing, ReturnFade = false, nil
local FaceActor, FaceMesh, StairActor, StairMesh, Fog
local FogBase

local function Clamp(Value, Low, High) return math.max(Low, math.min(High, Value)) end
local function Smooth(Value)
    local T = Clamp(Value, 0, 1)
    return T * T * (3 - 2 * T)
end
local function Sample(Keys, Time, Column)
    if Time <= Keys[1][1] then return Keys[1][Column] end
    for Index = 2, #Keys do
        local A, B = Keys[Index - 1], Keys[Index]
        if Time < B[1] then
            return A[Column] + (B[Column] - A[Column]) * Smooth((Time - A[1]) / (B[1] - A[1]))
        end
    end
    return Keys[#Keys][Column]
end

local function TreadTop(Tread) return -(Tread + 1) * Rise end
local function CryptPoint(X, Y, Z) return Vector.new(Crypt.x + X, Crypt.y + Y, Crypt.z + Z) end
local function Ankle(Tread, Side) return Tread * Run + AnkleInset, Side * FootSpread, TreadTop(Tread) + AnkleHeight end

local function CogOffset(ClipTime)
    local Phase = (ClipTime % RunLength) / RunLength * 10
    local Index = math.floor(Phase)
    local A, B = CogHeights[Index + 1], CogHeights[math.min(Index + 2, #CogHeights)]
    return A + (B - A) * (Phase - Index) - 0.915
end

-- Step k lands on tread FirstTread + k at FirstStep + k * Period; even steps use the right foot (world +Y).
local function FootTarget(Time, Right)
    local Side = Right and 1 or -1
    local Steps = math.floor((Time - FirstStep) / Period)
    local Last = Steps
    if (Last % 2 == 0) ~= Right then Last = Last - 1 end
    local LandTime = FirstStep + Last * Period
    local NextTime = LandTime + 2 * Period
    local From, To = FirstTread + Last, FirstTread + Last + 2
    local Ax, Ay, Az = Ankle(From, Side)
    local ToeDown, Plant = 0, 1
    local X, Y, Z = Ax, Ay, Az
    local Lift = NextTime - Swing
    if Time >= Lift then
        local U = (Time - Lift) / Swing
        local Bx, _, Bz = Ankle(To, Side)
        X = Ax + (Bx - Ax) * Smooth(U)
        Z = Az + (Bz - Az) * Smooth((U - 0.3) / 0.7) + 0.05 * math.sin(math.pi * U)
        ToeDown = 0.38 * math.sin(math.pi * Clamp((U - 0.35) / 0.75, 0, 1))
        Plant = 1 - 0.25 * math.sin(math.pi * U)
    elseif Time - LandTime < 0.1 then
        ToeDown = 0.16 * (1 - (Time - LandTime) / 0.1)
    end
    Z = Z + 0.15 * math.sin(ToeDown)
    return {
        Foot = Right and "R_Leg_02" or "L_Leg_02", Position = CryptPoint(X, Y, Z), Plant = Plant,
        ToeDown = ToeDown, GroundTime = Right and RightFlat or LeftFlat,
    }
end

local function AnimateDescent(Time)
    local Progress = (Time - FirstStep) / Period
    local ClipTime = 0.25 + Progress * RunLength / 2
    local X = (FirstTread + Progress) * Run - 0.04
    local Z = TreadTop(FirstTread + Progress) - 0.02 - 0.015 * math.cos(2 * math.pi * Progress) - CogOffset(ClipTime)
    StairActor:SetActorLocation(CryptPoint(X, 0, Z))
    StairMesh:SampleInPlaceAnimation(ClipTime, "Cog", { FootTarget(Time, true), FootTarget(Time, false) })
end

local function NavePoint(X, Y, Z) return Vector.new(Nave.x + X, Nave.y + Y, Nave.z + Z) end

-- Foot target on the flat nave floor from the footfall list: planted after landing, swinging into the next fall.
local function WalkFoot(Time, Right)
    local Last, Next
    for Index = (Right and 1 or 2), #Falls, 2 do
        if Falls[Index][1] <= Time then Last = Index else Next = Index; break end
    end
    Last = Last or (Right and 1 or 2)
    local Side = Right and 1 or -1
    local X, Z, ToeDown, Plant = Falls[Last][2], AnkleHeight, 0, 1
    if Next and Falls[Last][1] <= Time then
        local Span = Falls[Next][1] - Falls[Last][1]
        local SwingTime = math.min(0.42, Span * 0.8)
        local Lift = Falls[Next][1] - SwingTime
        if Time >= Lift then
            local U = (Time - Lift) / SwingTime
            X = Falls[Last][2] + (Falls[Next][2] - Falls[Last][2]) * Smooth(U)
            Z = AnkleHeight + 0.07 * math.sin(math.pi * U) * math.min(1, math.abs(Falls[Next][2] - Falls[Last][2]) / 0.4)
            ToeDown = 0.30 * math.sin(math.pi * Clamp((U - 0.3) / 0.7, 0, 1))
            Plant = 1 - 0.25 * math.sin(math.pi * U)
        end
    end
    return {
        Foot = Right and "R_Leg_02" or "L_Leg_02", Position = NavePoint(X, WalkY + Side * FootSpread, Z), Plant = Plant,
        ToeDown = ToeDown, GroundTime = Right and RightFlat or LeftFlat,
    }
end

-- Body follows the footfalls; the run cycle is played at the step rate so the hips and arms swing like a walk.
-- Turns the whole body instead of bones: the look-around and the startle on the slam read through the angle.
local BaseYaw
local function TurnBody(Time)
    if not BaseYaw then BaseYaw = FaceActor:GetActorTransform():GetRotator().Yaw end
    local Look = Time > 13.0 and Sample(LookKeys, Time, 2) * 0.8 or 0
    local Snap = Smooth((Time - 17.44) / 0.07) * 70
    local Transform = FaceActor:GetActorTransform()
    Transform:SetRotator(Rotator.new(0, BaseYaw + Look + Snap, 0))
    FaceActor:SetActorTransform(Transform)
end

local function AnimateWalk(Time)
    local T = math.min(Time, WalkEnd)
    local Index = 1
    while Index < #Falls and Falls[Index + 1][1] <= T do Index = Index + 1 end
    local A, B = Falls[Index], Falls[math.min(Index + 1, #Falls)]
    local U = B[1] > A[1] and Clamp((T - A[1]) / (B[1] - A[1]), 0, 1) or 1
    local Progress = (Index - 1) + U
    local ClipTime = 0.25 + Progress * RunLength / 2
    local BodyX = A[2] + (B[2] - A[2]) * U - BodyBehind
    local Settle = Smooth((Time - WalkEnd + 0.6) / 0.6)  -- bob fades out as he stops
    local Z = -0.02 - (1 - Settle) * (0.012 * math.cos(2 * math.pi * Progress) + CogOffset(ClipTime))
    FaceActor:SetActorLocation(NavePoint(BodyX, WalkY, Z))
    local Rotations
    if Time > 13.0 then
        local Yaw, Pitch = Sample(LookKeys, Time, 2), Sample(LookKeys, Time, 3)
        Rotations = {
            { Bone = "Neck_00", Yaw = Yaw * 0.45, Pitch = Pitch * 0.4 },
            { Bone = "Head_00", Yaw = Yaw * 0.55, Pitch = Pitch * 0.6, Roll = Yaw * -0.06 },
        }
    end
    TurnBody(Time)
    FaceMesh:SampleInPlaceAnimation(ClipTime, "Cog", { WalkFoot(T, true), WalkFoot(T, false) }, Rotations)
end

local function AnimateCloseUp(Time)
    FaceActor:SetActorLocation(NavePoint(4.0, WalkY, 0))
    TurnBody(Time)
    local Yaw, Pitch = Sample(LookKeys, Time, 2), Sample(LookKeys, Time, 3)
    -- Eyes lead the head by a beat and dart between holds.
    local Ahead = Sample(LookKeys, Time + 0.18, 2)
    local EyeYaw = Clamp((Ahead - Yaw) * 1.6 + 3 * math.sin(Time * 7.3) * (Time < 17 and 1 or 0.2), -22, 22)
    local Breath = 1.4 * math.sin((Time - 14) * 2 * math.pi / 1.15)
    FaceMesh:SampleInPlaceAnimation((Time - 14) * 0.8, "Cog", {}, {   -- {} not nil: a nil Targets drops the Rotations argument in the binding
        { Bone = "Spine_01", Pitch = 0.35 * Breath },
        { Bone = "Neck_00", Yaw = Yaw * 0.45, Pitch = Pitch * 0.4 },
        { Bone = "Head_00", Yaw = Yaw * 0.55, Pitch = Pitch * 0.6 + 0.3 * Breath, Roll = Yaw * -0.06 },
        { Bone = "L_Eye", Yaw = EyeYaw },
        { Bone = "R_Eye", Yaw = EyeYaw },
    })
end

-- Fog tint per cut: bright overcast on the moor, grey dusk in the village, nearly black indoors.
local function UpdateFog(Time)
    if not Fog then return end
    if Time < 4 then Fog:SetFogInscatteringColor(0.70, 0.74, 0.78)
    elseif Time < 8 then Fog:SetFogInscatteringColor(0.36, 0.39, 0.43)
    else Fog:SetFogInscatteringColor(0.03, 0.03, 0.035) end
end

local function UpdateOverlay(Time)
    local Fade = 1 - Smooth(Time / 0.6)
    -- 문이 닫힌 뒤 "그것은 파멸이다"가 끝나고 잠깐 여운을 둔 다음 계단 컷을 밝힘
    if Time >= 17.5 and Time < 19.9 then
        Fade = 1
    elseif Time >= 19.9 and Time < 20.4 then
        Fade = 1 - Smooth((Time - 19.9) / 0.5)
    elseif Time >= 23.55 then
        Fade = Smooth((Time - 23.55) / 0.45)
    end
    UI.SetCinematicOverlay(AspectRatio, Fade)
end

-- 대사 시작 시각을 지나는 프레임에 음성을 한 번 틀고, 음성 길이 동안 자막을 페이드 인/아웃
local function UpdateNarration(Time)
    local Previous = LastNarrationTime
    if Previous and Time < Previous then Previous = nil end   -- 되감기/재시작이면 다시 재생
    LastNarrationTime = Time
    local Text, Opacity = "", 0
    for _, Line in ipairs(Narration) do
        local Start, Finish = Line[1], Line[1] + Line[2] + SubtitleHold
        if Time >= Start and (Previous == nil or Previous < Start) and Time < Start + 0.3 then
            Audio.PlaySound(VoiceDir .. Line[4], 1)
        end
        if Time >= Start and Time < Finish then
            Text = Line[3]
            Opacity = math.min(Clamp((Time - Start) / SubtitleFade, 0, 1), Clamp((Finish - Time) / SubtitleFade, 0, 1))
        end
    end
    if UI.SetCinematicSubtitle then UI.SetCinematicSubtitle(Text, Opacity) end
end

local function ClearNarration()
    LastNarrationTime = nil
    if UI.SetCinematicSubtitle then UI.SetCinematicSubtitle("", 0) end
end

local function FindMesh(Name)
    local Character = World.FindActor(Name)
    return Character, Character and Character:GetSkeletalMeshComponent()
end

-- 대역 Hunter는 FHunterPose 없이 클립만 샘플링해 태도와 칼집이 없음. 플레이어와 같은 소켓(태도는 왼손, 칼집은 등)에 소품을 매 프레임 배치
local Props = {}
local function SpawnProps(Actor, Mesh, Name)
    if not Mesh then return end
    -- 첫 포즈 전까지는 대역이 서 있는 무대 밖 위치에 둠
    local Start = Transform.new()
    Start.Location = Actor:GetActorLocation()
    local Sword = World.SpawnStaticMesh(Name .. "_Sword", "LocalHunter/LS_Swd015.masset", Start, false)
    local Saya = World.SpawnStaticMesh(Name .. "_Saya", "LocalHunter/LS_Saya015.masset", Start, false)
    if Sword and Saya then table.insert(Props, { Mesh, Sword, Saya }) end
end

local function UpdateProps()
    for _, Set in ipairs(Props) do
        local Sword, Saya = Set[1]:GetHunterStanceProps()
        if Sword then
            Set[2]:SetActorTransform(Sword)
            Set[3]:SetActorTransform(Saya)
        end
    end
end

function BeginPlay()
    local _
    FaceActor, FaceMesh = FindMesh("Intro_HunterCloseUp")
    StairActor, StairMesh = FindMesh("Intro_HunterStairs")
    SpawnProps(FaceActor, FaceMesh, "Intro_HunterCloseUp")
    SpawnProps(StairActor, StairMesh, "Intro_HunterStairs")
    local MistActor = World.FindActor("TempleLowMist")
    Fog = MistActor and MistActor:GetComponentByClass("UHeightFogComponent")
    if Fog then
        local R, G, B = Fog:GetFogInscatteringColor()
        if R then FogBase = { R, G, B } else Fog = nil end
    end
end

local function RestoreFog()
    if Fog and FogBase then Fog:SetFogInscatteringColor(FogBase[1], FogBase[2], FogBase[3]) end
end

function Tick(DeltaTime)
    local Time = World.GetProjectPhase() == Sequence and World.GetSequencePlaybackTime(Sequence)
    if Time then
        if not Playing then
            Playing = true
            ReturnFade = nil
            local Ok, Started = pcall(Audio.PlayMusic, Soundtrack, SoundtrackVolume, false, Time)
            if not Ok or not Started then
                print("[FieldIntro] Failed to play " .. Soundtrack)
            end
        end
        -- 보스 인트로처럼 Enter로 건너뛰기. 시퀀스가 멈추면 다음 Tick에서 아래 정리 분기가 음악, 자막, 안개를 되돌림
        if World.SkipSequence and World.SkipSequence(Sequence) then
            Audio.StopAllSounds()
            return
        end
        if Time >= 18 and StairMesh then
            AnimateDescent(Time)
        elseif Time >= 14 and FaceMesh then
            AnimateCloseUp(Time)
        elseif Time >= 7 and FaceMesh then
            AnimateWalk(Time)
        end
        UpdateFog(Time)
        UpdateOverlay(Time)
        UpdateNarration(Time)
    elseif Playing then
        Playing = false
        Audio.StopMusic()
        ClearNarration()
        RestoreFog()
        ReturnFade = 1
        UI.SetCinematicOverlay(0, ReturnFade)
    elseif ReturnFade then
        ReturnFade = math.max(0, ReturnFade - DeltaTime / 0.35)
        UI.SetCinematicOverlay(0, ReturnFade)
        if ReturnFade == 0 then ReturnFade = nil end
    end
    UpdateProps()   -- 이번 프레임 포즈를 적용한 뒤 배치해 소품이 한 프레임 늦게 따라오지 않도록
end

function EndPlay()
    if Playing then
        Audio.StopMusic()
        RestoreFog()
        ClearNarration()
    end
    if Playing or ReturnFade then UI.SetCinematicOverlay(0, 0) end
end
