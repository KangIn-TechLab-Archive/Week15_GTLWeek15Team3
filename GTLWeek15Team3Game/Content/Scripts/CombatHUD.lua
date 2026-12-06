-- Owns the subscriptions for the combat HUD shown by the current scene.
local FieldHUD = "UI/CombatHUD_QuarterView.masset"
local BossHUD = "UI/CombatHUD_BossView.masset"
local DeathScreen = "UI/DeathScreen.masset"
local DeathFadeSeconds = 0.45
-- 사망 화면과 함께 한 번 재생. 음악 채널을 같이 쓰므로 보스 테마는 여기서 끊김
local DeathSound = "Audio/YouDied.mp3"
local AttributeSets = { "UCharacterBaseAttributeSet", "UDemoAttributeSet", "UHunterAttributeSet" }
local View
local IsBoss
local PlayerBinding
local PlayerDead = false
local DeathFadeElapsed
local TargetBinding
local PendingTarget
local BossHealthPercent
local BossTrailDelay
local StaminaNodes
local MinimapRoute
local MinimapRegion
local PotionNodes
local PotionShown = false
local GlyphNodes
local PotionGlyph = false
local Cooldowns = {}
local PlayerId
local Spirit, SpiritLevel = 0, 0
local HunterVisible = false
local GuideOpen = false
local GuideWeapon
local LastHints = {}
local LastGauge
local LastNotice
local LastEvade
local LastWeapon
local LastRunSecond, LastRunCleared, RunTimeVisible
local GaugeNodes = { "GaugeBackdrop", "GaugeLabel", "Gauge1Track", "Gauge2Track", "Gauge3Track",
    "Gauge1", "Gauge2", "Gauge3", "GaugeState" }
local Controls = { "ControlBackdrop", "ControlTitle", "ControlDivider",
    "Control1Label", "Control2Label", "Control3Label", "ControlNotice", "ControlGuideToggle" }
local HintGlyphs = { "Control1Key", "Control2Key", "Control3Key" }
local HintInputs = { "Control1Input", "Control2Input", "Control3Input" }
local TargetNodes

local function SetVisible(Nodes, Visible)
    for _, Node in ipairs(Nodes) do UI.SetVisible(View, Node, Visible) end
end

local function IsFinite(Value)
    return type(Value) == "number" and math.abs(Value) < math.huge
end

local function SetPotionCount(Count, Maximum)
    if not IsFinite(Count) or not IsFinite(Maximum) or Maximum < 0 then return false end
    Maximum = math.floor(Maximum)
    Count = math.max(0, math.min(Maximum, math.floor(Count)))
    PotionShown = true
    SetVisible(PotionNodes, true)
    UI.SetVisible(View, "PotionIcon", Count > 0)
    UI.SetVisible(View, "PotionIconEmpty", Count == 0)
    UI.SetVisible(View, "PotionKey", PotionGlyph)
    UI.SetText(View, "PotionCount", IsBoss and tostring(Count) or string.format("%d/%d", Count, Maximum))
    return true
end

local function SetSkillCooldown(Slot, Remaining, Duration)
    if IsBoss or not IsFinite(Slot) or Slot % 1 ~= 0 or Slot < 1 or Slot > 6
        or not IsFinite(Remaining) or not IsFinite(Duration) then return false end
    local Node = "Skill" .. Slot .. "Cooldown"
    if Remaining <= 0 or Duration <= 0 then
        Cooldowns[Slot] = nil
        UI.SetPercent(View, Node, 0, true)
        UI.SetVisible(View, Node, false)
    else
        Remaining = math.min(Remaining, Duration)
        Cooldowns[Slot] = { Remaining = Remaining, Duration = Duration, Node = Node }
        UI.SetPercent(View, Node, Remaining / Duration, true)
        UI.SetVisible(View, Node, true)
    end
    return true
end

local function TickCooldowns(DeltaTime)
    for Slot, Cooldown in pairs(Cooldowns) do
        Cooldown.Remaining = math.max(0, Cooldown.Remaining - DeltaTime)
        UI.SetPercent(View, Cooldown.Node, Cooldown.Remaining / Cooldown.Duration, true)
        if Cooldown.Remaining == 0 then
            UI.SetVisible(View, Cooldown.Node, false)
            Cooldowns[Slot] = nil
        end
    end
end

local function SetInputGlyph(Action, TexturePath)
    local Node = GlyphNodes[Action]
    if not Node or type(TexturePath) ~= "string" or not UI.SetImageTexture(View, Node, TexturePath) then
        return false
    end
    if Action == "UsePotion" then
        PotionGlyph = true
        UI.SetVisible(View, Node, PotionShown)
    end
    return true
end

local function ResetPlayerWidgets()
    Spirit, SpiritLevel = 0, 0
    PotionShown = false
    SetVisible(PotionNodes, false)
    UI.SetVisible(View, "PotionKey", false)
    UI.SetVisible(View, "PotionIcon", false)
    UI.SetVisible(View, "PotionIconEmpty", false)
    SetVisible({ "WeaponHammerHighlight", "WeaponSwordHighlight" }, false)
    if not IsBoss then
        for Slot = 1, 6 do SetSkillCooldown(Slot, 0, 0) end
    end
end

local function RenderEquipment(Hammer)
    UI.SetVisible(View, "WeaponHammerHighlight", Hammer)
    UI.SetVisible(View, "WeaponSwordHighlight", not Hammer)
    if IsBoss then
        UI.SetText(View, "WeaponTitle", Hammer and "그라지 · 해머" or "야도 · 태도")
    end
end

local function ClampPercent(Value, Maximum)
    if Maximum <= 0 then
        return 0
    end
    return math.max(0, math.min(1, Value / Maximum))
end

local Hints = {
    SwordBasic = { "기본 연계", "mouse_left" }, Thrust = { "찌르기", "mouse_right" },
    SpiritSlash = { "기인베기", "mouse_button_4" },
    SpiritSlashNoSpirit = { "기인베기 · 기인 부족", "mouse_button_4" },
    Foresight = { "간파베기", nil, "MB4 + 우클릭" },
    ForesightNoGuard = { "간파 · 방어 불가", nil, "MB4 + 우클릭" },
    Sheathe = { "특수 납도", nil, "MB4 + Space" },
    Draw = { "앉아발도베기", "mouse_left" },
    SpiritDraw = { "앉아발도 기인베기", "mouse_button_4" },
    HelmBreaker = { "투구 깨기", "mouse_button_4" },
    HammerBasic = { "평타", "key_q" }, Move = { "지면 이동", "mouse_right" },
    Charge = { "모으기", nil, "W 유지" },
    ChargeRelease = { "모으기 공격", nil, "W 놓기" },
    ChargeCancel = { "모으기 취소 · 대시", nil, "Space" },
    ChargeNoEvade = { "대시 기력 부족", nil, "Space" },
    ChargeMove = { "모으며 이동", "mouse_right" },
    SpinFollowup = { "회전 중 파생", "key_q" },
    SpinFinish = { "회전 마무리", nil, "E 놓기" },
    SpinCancel = { "회전 취소 · 이동", "mouse_right" },
}

local function RenderHint(Index, Hint)
    if LastHints[Index] == Hint then return end
    LastHints[Index] = Hint
    UI.SetText(View, "Control" .. Index .. "Label", Hint[1])
    local Glyph, Label = HintGlyphs[Index], HintInputs[Index]
    if Hint[2] then UI.SetImageTexture(View, Glyph, "UI/Sprites/inputs/" .. Hint[2] .. ".masset") end
    if Hint[3] then UI.SetText(View, Label, Hint[3]) end
    UI.SetVisible(View, Glyph, Hint[2] ~= nil)
    UI.SetVisible(View, Label, Hint[3] ~= nil)
end

local function RenderActionHints(State)
    if State.Hammer then
        if State.Whirlwind then
            RenderHint(1, Hints.SpinFollowup)
            RenderHint(2, Hints.SpinFinish)
            RenderHint(3, Hints.SpinCancel)
        elseif State.ChargeStage > 0 then
            RenderHint(1, Hints.ChargeRelease)
            RenderHint(2, State.HasEvadeStamina and Hints.ChargeCancel or Hints.ChargeNoEvade)
            RenderHint(3, Hints.ChargeMove)
        else
            RenderHint(1, Hints.HammerBasic)
            RenderHint(2, Hints.Charge)
            RenderHint(3, Hints.Move)
        end
    elseif State.DrawReady then
        RenderHint(1, Hints.Draw)
        RenderHint(2, Hints.SpiritDraw)
        RenderHint(3, Hints.Thrust)
    else
        RenderHint(1, Hints.SwordBasic)
        local Foresight = State.ForesightHasGuard and Hints.Foresight or Hints.ForesightNoGuard
        RenderHint(2, State.CanForesight and Foresight or Hints.Thrust)
        local SpiritSlash = State.HasSpiritSlashResource and Hints.SpiritSlash or Hints.SpiritSlashNoSpirit
        local Third = State.CanSheathe and Hints.Sheathe or SpiritSlash
        RenderHint(3, State.CanHelmBreaker and Hints.HelmBreaker or Third)
    end
end

local SpiritColors = { [0] = "없음", "흰색", "노랑", "빨강" }
local function RenderHunterGauge(State)
    local Value = State.Hammer and State.ChargeStage or (ClampPercent(Spirit, 100) * 3)
    local Label, Details
    if State.Hammer then
        Label = "모으기 " .. State.ChargeStage .. "/3"
        if State.Whirlwind then
            Details = "휠윈드"
        elseif State.ChargeQueued then
            Details = "W 유지 중 · 모으기 예약"
        elseif State.ChargeStage == 3 then
            Details = "W 놓기 · 정지 내려찍기 / 이동 회전"
        elseif State.ChargeStage > 0 then
            Details = "W를 놓아 공격"
        else
            Details = "W를 유지해 모으기"
        end
    else
        Label = string.format("기인 %d%%", math.floor(Spirit + 0.5))
        Details = string.format("색 단계 %s · 납도술 %d", SpiritColors[SpiritLevel] or SpiritLevel, State.QuickSheath)
    end
    if not LastGauge or LastGauge.Value ~= Value or LastGauge.Label ~= Label or LastGauge.Details ~= Details then
        LastGauge = { Value = Value, Label = Label, Details = Details }
        UI.SetText(View, "GaugeLabel", Label)
        UI.SetText(View, "GaugeState", Details)
        for Segment = 1, 3 do
            UI.SetPercent(View, "Gauge" .. Segment, ClampPercent(Value - Segment + 1, 1), true)
        end
    end
    local EvadeText
    if not State.HasEvadeStamina then
        EvadeText = State.Hammer and "대시 기력 부족 · Space" or "회피 기력 부족 · Space / I"
    end
    if LastEvade ~= EvadeText then
        LastEvade = EvadeText
        UI.SetVisible(View, "GaugeEvade", EvadeText ~= nil)
        if EvadeText then UI.SetText(View, "GaugeEvade", EvadeText) end
    end
end

local function RenderActionNotice(State)
    local Percent = 0
    local Text
    if State.Hammer then
        if State.Whirlwind then
            Text = "Space · 대시로 회전 취소"
        elseif State.ChargeStage > 0 then
            Text = "0.8초 2단계 · 1.6초 3단계"
        else
            Text = "E 유지 · 휠윈드    Space · 대시"
        end
    else
        local Seconds = math.ceil(State.WireSeconds)
        Text = Seconds > 0 and ("Y  날아차기 · " .. Seconds .. "초") or "Y  날아차기 준비"
        Percent = ClampPercent(State.WireSeconds, State.WireDuration)
    end
    if Text ~= LastNotice then
        LastNotice = Text
        UI.SetText(View, "ControlNotice", Text)
        UI.SetVisible(View, "ControlWireTrack", Percent > 0)
        UI.SetVisible(View, "ControlWireFill", Percent > 0)
    end
    if Percent > 0 then UI.SetPercent(View, "ControlWireFill", Percent, true) end
end

local SwordGuide = {
    "좌클릭 / J   기본 연계  ·  납도 대기 중 앉아발도베기",
    "우클릭 / H   찌르기",
    "좌우 동시 클릭   뒤로 빠지며 베기",
    "MB4 / K   기인베기  ·  납도 대기 중 앉아발도 기인베기",
    "MB4 + 우클릭 / U   연계 중 간파베기  ·  게이지 보유 시 방어",
    "MB4 + Space / L   연계 중 특수 납도",
    "Y → MB4   날아차기 명중 후 기인 색 1단계로 투구 깨기",
    "T   가까운 적 바라보기           O   납도술 0~3 순환",
}
local HammerGuide = {
    "Q   커서 방향 평타  ·  연타로 3타  ·  유지하면 반복",
    "우클릭   지면 이동  ·  평타와 휠윈드 취소",
    "W 유지 / 놓기   모으기 / 공격  ·  0.8초 2단계, 1.6초 3단계",
    "평타 중 W 유지   공격 종료 후 모으기  ·  먼저 놓으면 예약 취소",
    "모으기 중 우클릭   모으면서 지면 이동",
    "3단계에서 W 놓기   정지 시 내려찍기  ·  이동 시 최대 3회 회전",
    "E 유지   휠윈드  ·  대기·이동 중 시작  ·  커서로 방향 전환",
    "회전 중 E 놓기   기본 마무리  ·  Q   파생 마무리",
    "Space   커서 방향 대시  ·  기력 30 소비  ·  모으기·회전 취소",
}
local function RenderGuide(Hammer)
    if GuideWeapon == Hammer and GuideOpen then return end
    if GuideOpen then GuideWeapon = Hammer else GuideWeapon = nil end
    SetVisible({ "HunterGuideBackdrop", "HunterGuideTitle", "HunterGuideDivider" }, GuideOpen)
    local Lines = Hammer and HammerGuide or SwordGuide
    UI.SetText(View, "HunterGuideTitle", Hammer and "그라지 · 해머 조작" or "야도 · 태도 조작")
    for Index = 1, 12 do
        local Node = "HunterGuideLine" .. Index
        local Text = Lines[Index - 1]
        if Index == 1 then
            Text = Hammer and "B 무기 교체   R 회복약   P 상태 로그"
                or "WASD 이동   Space / I 회피   V 점프   B 무기 교체   R 회복약   P 상태 로그"
        end
        if Index == 11 and not Hammer then Text = "MB4 첫 번째 측면 버튼" end
        if Index == 12 then Text = "Tab   닫기" end
        UI.SetVisible(View, Node, GuideOpen and Text ~= nil)
        if GuideOpen and Text then UI.SetText(View, Node, Text) end
    end
end

local function SetHunterVisible(Visible)
    HunterVisible = Visible
    SetVisible(Controls, Visible)
    SetVisible(GaugeNodes, Visible)
    if not Visible then
        GuideOpen = false
        RenderGuide(false)
        SetVisible(HintGlyphs, false)
        SetVisible(HintInputs, false)
        SetVisible({ "GaugeEvade", "ControlWireTrack", "ControlWireFill" }, false)
    end
    LastHints, LastGauge, LastNotice, LastEvade = {}, nil, nil, nil
    LastWeapon = nil
end

local function RefreshHunterHUD(Pawn)
    local State = Pawn and Pawn:GetHunterHUDState()
    if not State then
        if HunterVisible then SetHunterVisible(false) end
        return
    end
    if not HunterVisible then SetHunterVisible(true) end
    if LastWeapon ~= State.Hammer then
        LastWeapon = State.Hammer
        UI.SetText(View, "ControlTitle", State.Hammer and "해머 조작" or "태도 조작")
        if not IsBoss then
            for Slot = 1, 6 do
                local KeyHint = "Skill" .. Slot .. "Key"
                SetVisible({ KeyHint, KeyHint .. "Back" }, not State.Hammer)
            end
        end
    end
    RenderHunterGauge(State)
    RenderActionHints(State)
    RenderActionNotice(State)
    if Input.WasPressed(Key.Tab) then
        GuideOpen = not GuideOpen
        RenderGuide(State.Hammer)
    elseif GuideOpen and GuideWeapon ~= State.Hammer then
        RenderGuide(State.Hammer)
    end
end

local function ResolveAttribute(ASC, Name)
    for _, Set in ipairs(AttributeSets) do
        local Path = Set .. "." .. Name
        if ASC:HasAttribute(Path) then
            return Path
        end
    end
end

local function Disconnect(Binding)
    if Binding then
        for _, Token in ipairs(Binding.Tokens) do
            Token:Disconnect()
        end
    end
end

local function Subscribe(Binding, Token)
    Binding.Tokens[#Binding.Tokens + 1] = Token
end

local function BindValues(Actor, HUD, Definitions, OnDeathChanged)
    local OK, ASC = pcall(function()
        local AbilitySystem = Actor:GetAbilitySystem()
        -- Checks that the ASC/avatar is ready before creating any subscriptions.
        AbilitySystem:HasAttribute("UCharacterBaseAttributeSet.Health")
        return AbilitySystem
    end)
    if not OK then
        return
    end

    local Binding = { Id = Actor.UUID, Tokens = {} }
    if OnDeathChanged then
        local function RefreshDeathState()
            OnDeathChanged(ASC:HasTag("State.Dead") or ASC:HasTag("Demo.State.Dead"))
        end
        Subscribe(Binding, ASC:OnTagChanged("State.Dead", RefreshDeathState))
        Subscribe(Binding, ASC:OnTagChanged("Demo.State.Dead", RefreshDeathState))
        RefreshDeathState()
    end
    for _, Definition in ipairs(Definitions) do
        local Node = Definition.Node
        if Definition.Tag then
            local Tag = Definition.Tag
            local Available = not Definition.Requires or ResolveAttribute(ASC, Definition.Requires) ~= nil
            if Definition.Visibility then SetVisible(Definition.Visibility, Available) end
            if Available then
                local function RefreshTag(Count)
                    if Definition.Render then
                        Definition.Render(Count > 0)
                    else
                        UI.SetVisible(HUD, Node, Count > 0)
                    end
                end
                Subscribe(Binding, ASC:OnTagChanged(Tag, RefreshTag))
                RefreshTag(ASC:GetTagCount(Tag))
            end
        else
            local Value = ResolveAttribute(ASC, Definition.Attribute)
            local Max = Definition.Max and ResolveAttribute(ASC, Definition.Max)
            local Available = Value ~= nil and (not Definition.Max or Max ~= nil)
            if Definition.Visibility then SetVisible(Definition.Visibility, Available) end
            if Available then
                local function Refresh(Immediate)
                    local Current = ASC:GetCurrent(Value)
                    local Maximum = Max and ASC:GetCurrent(Max)
                    if Definition.Render then
                        Definition.Render(Current, Maximum, Immediate)
                    elseif Maximum then
                        UI.SetPercent(HUD, Node, ClampPercent(Current, Maximum), Immediate or Definition.Immediate == true)
                    else
                        UI.SetText(HUD, Node, tostring(math.floor(Current + 0.5)))
                    end
                end
                local function OnChanged()
                    Refresh(false)
                end
                Subscribe(Binding, ASC:OnAttributeChanged(Value, OnChanged))
                if Max and Max ~= Value then
                    Subscribe(Binding, ASC:OnAttributeChanged(Max, OnChanged))
                end
                Refresh(true)
            end
        end
    end
    if #Binding.Tokens > 0 then
        return Binding
    end
end

local EquipmentValue = {
    Tag = "Equipment.Weapon.Hammer", Requires = "SpiritLevel", Visibility = { "WeaponKey" },
    Render = RenderEquipment,
}
local PlayerValues = {
    { Node = "HPBar", Attribute = "Health", Max = "MaxHealth", Immediate = true },
    { Attribute = "Spirit", Render = function(Value) Spirit = Value end },
    { Attribute = "SpiritLevel", Render = function(Value) SpiritLevel = Value end },
    { Attribute = "FlaskCharges", Max = "MaxFlaskCharges", Render = SetPotionCount },
    EquipmentValue,
}

local function IsConnected(Binding)
    if not Binding then return false end
    local Token = Binding.Tokens[1]
    return not Token.IsConnected or Token:IsConnected()
end

local function SetPlayerDead(Dead)
    PlayerDead = Dead
end

local function UpdateDeathScreen(DeltaTime, Defeated)
    if not Defeated then
        if DeathFadeElapsed then
            UI.Remove(DeathScreen)
            DeathFadeElapsed = nil
        end
        return
    end

    if not DeathFadeElapsed then
        if not UI.Show(DeathScreen, 100) then return end
        DeathFadeElapsed = 0
        local Ok, Played = pcall(Audio.PlayMusic, DeathSound, 1, false)
        if not Ok or not Played then print("[CombatHUD] Failed to play " .. DeathSound) end
    elseif DeathFadeElapsed >= DeathFadeSeconds then
        return
    end

    DeathFadeElapsed = math.min(DeathFadeSeconds, DeathFadeElapsed + math.max(0, DeltaTime))
    local Progress = DeathFadeElapsed / DeathFadeSeconds
    local Opacity = Progress * Progress * (3 - 2 * Progress)
    UI.SetOpacity(DeathScreen, "Shade", Opacity)
    UI.SetOpacity(DeathScreen, "Message", Opacity)
end

local function RefreshPlayer(Pawn)
    local PawnId = Pawn and Pawn.UUID
    if PlayerId ~= PawnId then
        PlayerId = PawnId
        ResetPlayerWidgets()
    end
    if PlayerBinding and PlayerBinding.Id == PawnId and IsConnected(PlayerBinding) then
        return
    end

    Disconnect(PlayerBinding)
    PlayerBinding = Pawn and BindValues(Pawn, View, PlayerValues, SetPlayerDead) or nil
    if not PlayerBinding then
        UI.SetPercent(View, "HPBar", 0, true)
        SetVisible(StaminaNodes, false)
    end
end

local function InvalidatePlayerBinding()
    Disconnect(PlayerBinding)
    PlayerBinding = nil
end

local function ClearTarget()
    Disconnect(TargetBinding)
    TargetBinding = nil
    BossHealthPercent, BossTrailDelay = nil, nil
    SetVisible(TargetNodes, false)
end

local function UpdateBossTrail(Percent, Immediate)
    if Immediate or not BossHealthPercent or Percent > BossHealthPercent then
        BossTrailDelay = nil
        UI.SetPercent(View, "BossHPTrail", Percent, true)
    elseif Percent < BossHealthPercent then
        BossTrailDelay = 0.55
    end
    BossHealthPercent = Percent
end

local function SetTarget(Target, DisplayName)
    if not Target or not Target:IsValid() then
        ClearTarget()
        return
    end
    if TargetBinding and TargetBinding.Id == Target.UUID and IsConnected(TargetBinding) then return end
    ClearTarget()
    local Prefix = IsBoss and "Boss" or "Target"
    UI.SetText(View, Prefix .. "Name", DisplayName or Target.Name)
    local Binding, Defeated
    Binding = BindValues(Target, View, {
        { Attribute = "Health", Max = "MaxHealth", Render = function(Current, Maximum, Immediate)
            if not IsBoss and Current <= 0 then
                Defeated = true
                if Binding and TargetBinding == Binding then ClearTarget() end
                return
            end
            SetVisible(TargetNodes, Maximum > 0 and Current > 0)
            local Percent = ClampPercent(Current, Maximum)
            UI.SetPercent(View, Prefix .. "HPBar", Percent, true)
            if IsBoss then UpdateBossTrail(Percent, Immediate) end
        end },
    })
    if Defeated then Disconnect(Binding) else TargetBinding = Binding end
end

local function QueueTarget(Target, DisplayName)
    -- Bind on the HUD's tick so the subscriptions belong to the HUD script.
    PendingTarget = { Actor = Target, Name = DisplayName }
end

-- 입구를 넘어 전투(또는 인트로)가 시작되기 전까지는 보스 이름과 체력바를 숨김. GameMode가 없는 검증 맵은 바로 표시
local BeforeEntry = { Title = true, FieldIntro = true, Field = true, AwaitingEntry = true }

local function RefreshBossTarget()
    local Phase = World.GetProjectPhase and World.GetProjectPhase()
    if Phase and BeforeEntry[Phase] then return end
    if not TargetBinding then
        local Boss = World.FindActor("Malenia")
        if Boss then SetTarget(Boss, "말레니아") end
    end
end

local function RefreshRunTime()
    -- 월드가 측정한 한 판의 시간을 표시. 보스 처치 후에는 최종 기록을 그대로 유지
    if LastRunCleared or not World.GetRunTime then return end
    local Elapsed, Cleared = World.GetRunTime()
    -- 필드를 거치지 않은 보스방 단독 실행에서는 측정값이 없으므로 시간 표시 전체를 숨김
    local Visible = Elapsed ~= nil
    if Visible ~= RunTimeVisible then
        SetVisible({ "RunTimeBackdrop", "RunTimeLabel", "RunTimeValue" }, Visible)
        RunTimeVisible = Visible
    end
    if not Visible then return end
    local Second = math.floor(Elapsed)
    if Cleared ~= LastRunCleared then
        UI.SetText(View, "RunTimeLabel", Cleared and "클리어 타임" or "경과 시간")
        LastRunCleared = Cleared
    end
    -- 초가 바뀔 때만 숫자 갱신. 긴 판은 시 단위를 추가해 분과 초의 자리를 유지
    if Second ~= LastRunSecond then
        local Minutes = math.floor(Second / 60)
        local Time = Minutes < 60 and string.format("%02d:%02d", Minutes, Second % 60)
            or string.format("%d:%02d:%02d", math.floor(Minutes / 60), Minutes % 60, Second % 60)
        UI.SetText(View, "RunTimeValue", Time)
        LastRunSecond = Second
    end
end

local function RefreshObjective(Remaining, Alive, Kills, Open)
    local Text = Open and "균열을 통과하세요" or string.format("망령 처치 %d / %d", Kills, Remaining + Alive + Kills)
    local Encounter = World.OssuaryEncounter
    if not Open and Encounter and Encounter.Graves and Encounter.Graves > 0 then
        Text = string.format("석관 정리 %d / %d", Encounter.ClearedGraves, Encounter.Graves)
    end
    UI.SetText(View, "QuestTitle", "납골당")
    UI.SetText(View, "ObjectiveText", Text)
    UI.SetOpacity(View, "MinimapGoal", Open and 1 or 0.45)
end

local function InitMinimap()
    local Start = World.FindActor("BlockoutPlayer")
    local Encounter = World.FindActor("FirstEncounter")
    local Portal = World.FindActor("PortalTrigger")
    if not Start or not Encounter or not Portal then
        UI.SetVisible(View, "MinimapPlayer", false)
        return
    end
    MinimapRoute = {
        { X = Start:GetActorLocation().x, Left = -230, Top = 118, Region = "성문 앞" },
        { X = Encounter:GetActorLocation().x, Left = -153, Top = 84, Region = "납골당" },
        { X = Portal:GetActorLocation().x, Left = -83, Top = 56, Region = "균열 진입로" },
    }
end

local function RefreshMinimap(Pawn)
    if not MinimapRoute then return end
    UI.SetVisible(View, "MinimapPlayer", Pawn ~= nil)
    if not Pawn then return end

    -- The three room shapes are schematic. Map the player's route progress to their authored positions.
    local X = Pawn:GetActorLocation().x
    local Start, Encounter, Portal = MinimapRoute[1], MinimapRoute[2], MinimapRoute[3]
    local From, To = Start, Encounter
    if X >= Encounter.X then From, To = Encounter, Portal end
    local Progress = ClampPercent(X - From.X, To.X - From.X)
    UI.SetPosition(View, "MinimapPlayer", From.Left + (To.Left - From.Left) * Progress,
        From.Top + (To.Top - From.Top) * Progress)
    local Region = Progress < 0.5 and From.Region or To.Region
    if Region ~= MinimapRegion then
        MinimapRegion = Region
        UI.SetText(View, "MinimapTitle", Region)
    end
end

function BeginPlay()
    IsBoss = Script.Name == "CombatHUDBoss"
    View = IsBoss and BossHUD or FieldHUD
    PotionNodes = IsBoss and { "PotionSlot", "PotionCount" }
        or { "PotionBase", "PotionFrame", "PotionCount" }
    GlyphNodes = { SwapWeapon = "WeaponKey", UsePotion = "PotionKey",
        Primary = "Control1Key", Secondary = "Control2Key", Tertiary = "Control3Key" }
    StaminaNodes = IsBoss and { "StaminaBarBase", "StaminaBar", "StaminaBarTrim", "StaminaBarEdge" }
        or { "StaminaBar" }
    PlayerValues[#PlayerValues + 1] = {
        Node = "StaminaBar", Attribute = "Stamina", Max = "MaxStamina", Immediate = true, Visibility = StaminaNodes,
    }
    TargetNodes = IsBoss and { "BossName", "BossHPBase", "BossHPBar", "BossHPTrail", "BossHPFrame", "BossHPTrim" }
        or { "TargetName", "TargetHPBase", "TargetHPBar", "TargetHPFrame" }
    UI.SetDesignHeight(900)
    if not UI.Show(View, 10) then return end
    LastRunSecond, LastRunCleared, RunTimeVisible = nil, nil, true
    RefreshRunTime()
    ClearTarget()
    World.SetCombatHUDTarget = QueueTarget
    World.RefreshCombatHUDPlayer = InvalidatePlayerBinding
    -- Inventory, ability and input owners deliver their current values here when they change.
    World.SetCombatHUDPotionCount = SetPotionCount
    World.SetCombatHUDSkillCooldown = SetSkillCooldown
    World.SetCombatHUDInputGlyph = SetInputGlyph
    SetInputGlyph("SwapWeapon", "UI/Sprites/inputs/key_b.masset")
    SetInputGlyph("UsePotion", "UI/Sprites/inputs/key_r.masset")
    ResetPlayerWidgets()
    SetVisible({ "WeaponHammerHighlight", "WeaponSwordHighlight", "WeaponKey" }, false)
    SetHunterVisible(false)
    if IsBoss then
        RefreshBossTarget()
    else
        SetVisible({ "ViewHint", "ViewHintKey" }, false)
        World.OnOssuaryEncounterChanged = RefreshObjective
        InitMinimap()
        local Encounter = World.OssuaryEncounter
        if Encounter and Encounter.Kills then
            RefreshObjective(Encounter.Remaining, Encounter.Alive, Encounter.Kills, Encounter.PortalOpen)
        end
    end
    local Pawn = World.GetPlayerPawn()
    RefreshPlayer(Pawn)
    RefreshHunterHUD(Pawn)
end

function Tick(DeltaTime)
    if UI.IsShown(View) then
        RefreshRunTime()
        local Pawn = World.GetPlayerPawn()
        RefreshPlayer(Pawn)
        local Phase = World.GetProjectPhase and World.GetProjectPhase()
        local Defeated = Phase == "Defeated" or (not Phase and PlayerDead)
        UpdateDeathScreen(DeltaTime, Defeated)
        RefreshHunterHUD(Pawn)
        if PendingTarget then
            SetTarget(PendingTarget.Actor, PendingTarget.Name)
            PendingTarget = nil
        end
        if TargetBinding and not IsConnected(TargetBinding) then ClearTarget() end
        if IsBoss then RefreshBossTarget() end
        if BossTrailDelay then
            BossTrailDelay = BossTrailDelay - DeltaTime
            if BossTrailDelay <= 0 then
                BossTrailDelay = nil
                UI.SetPercent(View, "BossHPTrail", BossHealthPercent)
            end
        end
        if not IsBoss then RefreshMinimap(Pawn) end
        TickCooldowns(DeltaTime)
    end
end

function EndPlay()
    PlayerDead = false
    UpdateDeathScreen(0, false)
    Disconnect(PlayerBinding)
    PlayerBinding = nil
    Disconnect(TargetBinding)
    TargetBinding = nil
    PendingTarget = nil
    if World.SetCombatHUDTarget == QueueTarget then World.SetCombatHUDTarget = nil end
    if World.SetCombatHUDPotionCount == SetPotionCount then World.SetCombatHUDPotionCount = nil end
    if World.RefreshCombatHUDPlayer == InvalidatePlayerBinding then World.RefreshCombatHUDPlayer = nil end
    if World.SetCombatHUDSkillCooldown == SetSkillCooldown then World.SetCombatHUDSkillCooldown = nil end
    if World.SetCombatHUDInputGlyph == SetInputGlyph then World.SetCombatHUDInputGlyph = nil end
    if World.OnOssuaryEncounterChanged == RefreshObjective then World.OnOssuaryEncounterChanged = nil end
    if View then
        UI.Remove(View)
    end
end
