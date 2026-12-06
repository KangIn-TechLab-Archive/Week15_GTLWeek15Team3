-- Owns the subscriptions for the combat HUD shown by the current scene.
-- 왼쪽 위: HP, 스태미나, 회복약 n / 3, (태도일 때) 칼 모양 기인 게이지
-- 오른쪽: 무기별 스킬 안내 목록. 키 아이콘은 마지막에 쓴 장치(키보드·마우스 / PS / Xbox)를 따라 바뀜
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
local GlyphNodes
local PlayerId
local Spirit, SpiritLevel = 0, 0
local FlaskCount
local HunterVisible = false
local LastWeapon
local LastRunSecond, LastRunCleared, RunTimeVisible
local TargetNodes

-- 스킬 안내 줄 노드 (에셋은 Scripts/UpdateCombatHUDGuide.ps1이 만듦)
local RowCount = 9
local RowHeight = 34
local GuideTop
local RowParts = { "Back", "KeyBack", "Key1", "KeyText1", "Key2", "KeyText2", "Name", "Reason" }
local SwordNodes = { "SwordBase", "SwordSpirit", "SwordEdge", "SwordLevelText", "SwordSpiritText", "SwordTimeText" }
local LastRows = {}
local LastSword = {}
local LastDevice
-- 사냥꾼 능력치(스태미나, 회복약, 기인)는 무기 자세가 준비된 뒤에 붙으므로, 그때 플레이어 바인딩을 다시 만듦
local NeedsRebind = false

local function SetVisible(Nodes, Visible)
    for _, Node in ipairs(Nodes) do UI.SetVisible(View, Node, Visible) end
end

local function IsFinite(Value)
    return type(Value) == "number" and math.abs(Value) < math.huge
end

local function ClampPercent(Value, Maximum)
    if Maximum <= 0 then
        return 0
    end
    return math.max(0, math.min(1, Value / Maximum))
end

local function SetPotionCount(Count, Maximum)
    if not IsFinite(Count) or not IsFinite(Maximum) or Maximum < 0 then return false end
    Maximum = math.floor(Maximum)
    Count = math.max(0, math.min(Maximum, math.floor(Count)))
    FlaskCount = Count
    SetVisible({ "FlaskText" }, true)
    UI.SetVisible(View, "FlaskIcon", Count > 0)
    UI.SetVisible(View, "FlaskIconEmpty", Count == 0)
    UI.SetText(View, "FlaskText", string.format("회복약 %d / %d", Count, Maximum))
    return true
end

-- 스킬 쿨다운 칸은 스킬 안내 목록으로 바뀌어 없음 (외부 호출 호환용)
local function SetSkillCooldown()
    return false
end

local function SetInputGlyph(Action, TexturePath)
    local Node = GlyphNodes[Action]
    return Node ~= nil and type(TexturePath) == "string" and UI.SetImageTexture(View, Node, TexturePath)
end

local function ResetPlayerWidgets()
    Spirit, SpiritLevel = 0, 0
    FlaskCount = nil
    SetVisible({ "FlaskIcon", "FlaskIconEmpty", "FlaskText" }, false)
    SetVisible({ "WeaponHammerHighlight", "WeaponSwordHighlight" }, false)
end

local function RenderEquipment(Hammer)
    UI.SetVisible(View, "WeaponHammerHighlight", Hammer)
    UI.SetVisible(View, "WeaponSwordHighlight", not Hammer)
    UI.SetText(View, "WeaponTitle", Hammer and "그라지 · 해머" or "야도 · 태도")
end

-- ── 키 아이콘 ──
-- 버튼 이름 → 장치별 아이콘. 표에 없는 글자는 그대로 글자로 표시 ("+", "유지 → 놓기")
local Glyphs = {
    KeyboardMouse = {
        LMB = "inputs/mouse_left", RMB = "inputs/mouse_right", MB4 = "inputs/mouse_button_4",
        Space = "inputs/key_space", Y = "inputs/key_y", R = "inputs/key_r",
        Q = "inputs/key_q", W = "inputs/key_w", E = "inputs/key_e",
    },
    PlayStation = {
        Triangle = "inputs/gamepad/ps5_triangle", Circle = "inputs/gamepad/ps5_circle",
        Cross = "inputs/gamepad/ps5_cross", Square = "inputs/gamepad/ps5_square",
        L2 = "inputs/gamepad/ps5_l2", R2 = "inputs/gamepad/ps5_r2", LS = "inputs/gamepad/ps5_left_stick",
    },
    Xbox = {
        Triangle = "inputs/gamepad/xbox_series_y", Circle = "inputs/gamepad/xbox_series_b",
        Cross = "inputs/gamepad/xbox_series_a", Square = "inputs/gamepad/xbox_series_x",
        L2 = "inputs/gamepad/xbox_series_lt", R2 = "inputs/gamepad/xbox_series_rt",
        LS = "inputs/gamepad/xbox_series_left_stick",
    },
}
-- 가로로 긴 아이콘 (너비 / 높이)
local GlyphAspect = { ["inputs/key_space"] = 1.5 }
local GlyphSize = 22
local KeyColumnLeft, KeyColumnWidth = -420, 116
local KeyFontSize = 13

-- 마우스 이동만으로는 바뀌지 않음 (버튼 입력이나 스틱 기울임에서만 바뀜, 엔진 Input이 판정)
local function CurrentDevice()
    if Input.GetLastDevice() ~= "Gamepad" then return "KeyboardMouse" end
    return Input.GetPadType() == "PlayStation" and "PlayStation" or "Xbox"
end

-- 글자 너비 대략값 (영문·기호는 좁고 한글·화살표는 글자 크기만큼)
local function TextWidth(Text)
    -- LuaJIT에는 utf8 라이브러리가 없으므로 UTF-8 첫 바이트로 글자를 셈
    local Width = 0
    for Index = 1, #Text do
        local Byte = Text:byte(Index)
        if Byte == 32 then
            Width = Width + KeyFontSize * 0.3
        elseif Byte < 128 then
            Width = Width + KeyFontSize * 0.6
        elseif Byte >= 192 then
            Width = Width + KeyFontSize
        end
    end
    return Width
end

-- ── 스킬 안내 목록 ──
-- Kbm / Pad: 버튼 이름 또는 글자 차례. Eval(State) → 상태("hot" / "off"), 바꿀 이름, 이유
local SwordRows = {
    { Name = "기본 연계", Kbm = { "LMB" }, Pad = { "Triangle" },
        Eval = function(S) if S.DrawReady then return "hot", "앉아발도베기" end end },
    { Name = "찌르기", Kbm = { "RMB" }, Pad = { "Circle" } },
    { Name = "뒤로 빠지며 베기", Kbm = { "LMB", "+", "RMB" }, Pad = { "Triangle", "+", "Circle" } },
    { Name = "기인베기", Kbm = { "MB4" }, Pad = { "R2" },
        Eval = function(S)
            if not S.HasSpiritSlashResource then return "off", nil, "기인 부족" end
            if S.DrawReady then return "hot", "앉아발도 기인베기 · 패링" end
        end },
    { Name = "간파베기", Kbm = { "MB4", "+", "RMB" }, Pad = { "R2", "+", "Circle" },
        Eval = function(S) if S.CanForesight then return "hot" end return "off", nil, "공격 중에만" end },
    { Name = "특수 납도", Kbm = { "MB4", "+", "Space" }, Pad = { "R2", "+", "Cross" },
        Eval = function(S) if S.CanSheathe then return "hot" end return "off", nil, "공격 중에만" end },
    { Name = "날아차기 → 내려찍기", Kbm = { "Y" }, Pad = { "L2", "유지 +", "Triangle" },
        Eval = function(S)
            if S.CanWire then return end
            if SpiritLevel <= 0 then return "off", nil, "기인 1칸 필요" end
            return "off"
        end },
    { Name = "구르기", Kbm = { "Space" }, Pad = { "Cross" },
        Eval = function(S) if not S.HasEvadeStamina then return "off", nil, "스태미나 부족" end end },
    { Name = "회복약", Kbm = { "R" }, Pad = { "Square" },
        Eval = function() if FlaskCount == 0 then return "off", nil, "회복약 없음" end end },
}
local HammerRows = {
    { Name = "이동", Kbm = { "RMB" }, Pad = { "LS" } },
    { Name = "평타 3연타", Kbm = { "Q" }, Pad = { "Triangle" },
        Eval = function(S) if S.Whirlwind then return "hot", "휠윈드 마무리" end end },
    { Name = "모으기", Kbm = { "W", "유지 → 놓기" }, Pad = { "R2", "유지 → 놓기" } },
    { Name = "휠윈드", Kbm = { "E", "유지 → 놓기" }, Pad = { "Circle", "유지 → 놓기" } },
    { Name = "대시", Kbm = { "Space" }, Pad = { "Cross" },
        Eval = function(S) if not S.HasEvadeStamina then return "off", nil, "스태미나 부족" end end },
    { Name = "회복약", Kbm = { "R" }, Pad = { "Square" },
        Eval = function() if FlaskCount == 0 then return "off", nil, "회복약 없음" end end },
}

local RowColors = {
    Back = { 0.267, 0.267, 0.255, 0.80 }, BackHot = { 0.39, 0.22, 0.02, 0.92 },
    Key = { 0.37, 0.37, 0.35, 0.95 }, KeyOff = { 0.17, 0.17, 0.165, 0.95 },
    Text = { 0.95, 0.94, 0.91, 1 }, TextOff = { 0.53, 0.53, 0.50, 1 },
}

local function SetColor(Node, Color)
    UI.SetColor(View, Node, Color[1], Color[2], Color[3], Color[4])
end

-- 키 칸 안에 아이콘과 글자를 차례대로 가운데 정렬해 배치
local function LayoutKeys(Row, Top, Tokens, Device, Off)
    local Map = Glyphs[Device]
    local Items, Total = {}, 0
    for _, Token in ipairs(Tokens) do
        local Path = Map[Token]
        local Width = Path and GlyphSize * (GlyphAspect[Path] or 1) or TextWidth(Token)
        Items[#Items + 1] = { Path = Path, Text = not Path and Token or nil, Width = Width }
        Total = Total + Width
    end
    Total = Total + 4 * math.max(0, #Items - 1)
    local X = KeyColumnLeft + math.max(4, (KeyColumnWidth - Total) * 0.5)
    local Glyph, Label = 0, 0
    for _, Item in ipairs(Items) do
        if Item.Path then
            Glyph = Glyph + 1
            local Node = Row .. "Key" .. Glyph
            if Glyph <= 2 then
                UI.SetImageTexture(View, Node, "UI/Sprites/" .. Item.Path .. ".masset")
                UI.SetSize(View, Node, Item.Width, GlyphSize)
                UI.SetPosition(View, Node, X, Top + 4)
                UI.SetOpacity(View, Node, Off and 0.45 or 1)
                UI.SetVisible(View, Node, true)
            end
        else
            Label = Label + 1
            local Node = Row .. "KeyText" .. Label
            if Label <= 2 then
                UI.SetText(View, Node, Item.Text)
                UI.SetPosition(View, Node, X, Top + 3)
                SetColor(Node, Off and RowColors.TextOff or RowColors.Text)
                UI.SetVisible(View, Node, true)
            end
        end
        X = X + Item.Width + 4
    end
    for Index = Glyph + 1, 2 do UI.SetVisible(View, Row .. "Key" .. Index, false) end
    for Index = Label + 1, 2 do UI.SetVisible(View, Row .. "KeyText" .. Index, false) end
end

local function RenderRow(Index, Definition, State, Device)
    local Row = "Row" .. Index
    local Mode, Name, Why
    if Definition.Eval then Mode, Name, Why = Definition.Eval(State) end
    Name = Name or Definition.Name
    local Off = Mode == "off"
    local Signature = table.concat({ Device, Definition.Name, Mode or "", Name, Why or "" }, "|")
    if LastRows[Index] == Signature then return end
    LastRows[Index] = Signature

    local Top = GuideTop + (Index - 1) * RowHeight
    SetColor(Row .. "Back", Mode == "hot" and RowColors.BackHot or RowColors.Back)
    SetColor(Row .. "KeyBack", Off and RowColors.KeyOff or RowColors.Key)
    LayoutKeys(Row, Top, Device == "KeyboardMouse" and Definition.Kbm or Definition.Pad, Device, Off)
    UI.SetText(View, Row .. "Name", Name)
    SetColor(Row .. "Name", Off and RowColors.TextOff or RowColors.Text)
    UI.SetText(View, Row .. "Reason", Why and ("· " .. Why) or "")
    SetVisible({ Row .. "Back", Row .. "KeyBack", Row .. "Name" }, true)
    UI.SetVisible(View, Row .. "Reason", Why ~= nil)
end

local function HideRow(Index)
    if LastRows[Index] == false then return end
    LastRows[Index] = false
    for _, Part in ipairs(RowParts) do UI.SetVisible(View, "Row" .. Index .. Part, false) end
end

local function RenderSkillGuide(State)
    local Device = CurrentDevice()
    if Device ~= LastDevice then
        LastDevice = Device
        LastRows = {}
    end
    local Rows = State.Hammer and HammerRows or SwordRows
    for Index = 1, RowCount do
        if Rows[Index] then RenderRow(Index, Rows[Index], State, Device) else HideRow(Index) end
    end
end

-- ── 칼 게이지 ──
-- 칼날은 스프라이트 캔버스 560 중 x 150~545. 값 0~1을 그 구간 비율로 바꿈
local function BladePercent(Value)
    return (150 + 395 * math.max(0, math.min(1, Value))) / 560
end
local LevelColors = { { 0.95, 0.94, 0.91, 1 }, { 0.98, 0.78, 0.46, 1 }, { 0.89, 0.29, 0.29, 1 } }
local LevelNames = { "흰색", "노랑", "빨강" }

local function RenderSwordGauge(State)
    local Level = math.max(0, math.min(3, math.floor(SpiritLevel + 0.5)))
    local Fill = BladePercent(ClampPercent(Spirit, 100))
    local Remaining = Level > 0 and ClampPercent(State.ColorSeconds, State.ColorDuration) or 0
    local Seconds = Level > 0 and math.ceil(State.ColorSeconds) or 0
    local SpiritText = "기인 " .. math.floor(Spirit + 0.5)

    if LastSword.Fill ~= Fill then
        LastSword.Fill = Fill
        UI.SetPercent(View, "SwordSpirit", Fill, true)
    end
    if LastSword.Level ~= Level then
        LastSword.Level = Level
        UI.SetVisible(View, "SwordEdge", Level > 0)
        if Level > 0 then SetColor("SwordEdge", LevelColors[Level]) end
        UI.SetText(View, "SwordLevelText", Level > 0 and (LevelNames[Level] .. " " .. Level .. "칸") or "색 없음")
    end
    if Level > 0 and LastSword.Remaining ~= Remaining then
        LastSword.Remaining = Remaining
        UI.SetPercent(View, "SwordEdge", BladePercent(Remaining), true)
    end
    if LastSword.Seconds ~= Seconds then
        LastSword.Seconds = Seconds
        UI.SetText(View, "SwordTimeText", Level > 0 and ("색 " .. Seconds .. "초") or "")
    end
    if LastSword.SpiritText ~= SpiritText then
        LastSword.SpiritText = SpiritText
        UI.SetText(View, "SwordSpiritText", SpiritText)
    end
end

local function SetHunterVisible(Visible)
    HunterVisible = Visible
    LastRows, LastSword, LastWeapon, LastDevice = {}, {}, nil, nil
    if not Visible then
        SetVisible(SwordNodes, false)
        for Index = 1, RowCount do HideRow(Index) end
    end
end

local function RefreshHunterHUD(Pawn)
    local State = Pawn and Pawn:GetHunterHUDState()
    if not State then
        if HunterVisible then SetHunterVisible(false) end
        return
    end
    if not HunterVisible then SetHunterVisible(true); NeedsRebind = true end
    if LastWeapon ~= State.Hammer then
        LastWeapon = State.Hammer
        LastRows, LastSword = {}, {}
        SetVisible(SwordNodes, not State.Hammer)
    end
    if not State.Hammer then RenderSwordGauge(State) end
    RenderSkillGuide(State)
end

-- 화면 가운데 아래 출혈 누적 게이지: 쌓이는 동안만 보이고, 터지면 잠깐 꽉 찬 채로 깜빡인 뒤 사라짐
local BleedNodes = { "BleedIcon", "BleedBar" }
local BleedFill = { 0.62, 0.07, 0.08, 1.0 }
local BleedBurstColor = { 1.0, 0.22, 0.20, 1.0 }
local BleedBurstTime = 0.7
local Bleed = { Shown = false, Percent = -1, Burst = 0 }

local function SetBleedShown(Shown)
    if Bleed.Shown ~= Shown then
        Bleed.Shown = Shown
        SetVisible(BleedNodes, Shown)
    end
end

local function RefreshBleed(Pawn, DeltaTime)
    local OK, Stacks, Limit = pcall(function()
        return Pawn:GetAbilitySystem():GetEffectStacks("GE_CharacterBase_Bleed")
    end)
    if not OK or not Limit or Limit <= 0 then
        Stacks, Limit = 0, 100
    end
    local Percent = math.max(0, math.min(1, Stacks / Limit))

    -- 높이 쌓였다가 한 번에 0이 되면 출혈 폭발로 보고 꽉 찬 게이지를 잠깐 보여줌
    if Percent <= 0 and Bleed.Percent >= 0.5 then
        Bleed.Burst = BleedBurstTime
        SetColor("BleedBar", BleedBurstColor)
        UI.SetPercent(View, "BleedBar", 1, true)
    end
    if Bleed.Burst > 0 then
        Bleed.Burst = Bleed.Burst - (DeltaTime or 0)
        local Blink = math.floor(Bleed.Burst / 0.1) % 2 == 0
        UI.SetOpacity(View, "BleedBar", Blink and 1 or 0.45)
        SetBleedShown(true)
        if Bleed.Burst <= 0 then
            UI.SetOpacity(View, "BleedBar", 1)
            SetColor("BleedBar", BleedFill)
            Bleed.Percent = -1
        else
            Bleed.Percent = Percent
            return
        end
    end

    SetBleedShown(Percent > 0)
    if Percent > 0 and Bleed.Percent ~= Percent then
        UI.SetPercent(View, "BleedBar", Percent, Bleed.Percent < 0)
    end
    Bleed.Percent = Percent
end

-- 피해 숫자(Combat Text): 맞은 액터 머리 위(액터 위치는 캡슐 중심)에서 떠올라 사라짐. 월드 위치를 매 프레임 화면으로 옮겨 카메라가 움직여도 제자리
local DamageSlots = 12
local DamageLife, DamageRise, DamageBoxWidth = 1.1, 52, 200
local DamageColors = {
    Enemy = { 1.0, 0.93, 0.78, 1.0 },
    Player = { 0.95, 0.32, 0.26, 1.0 },
}
local DamagePool = {}
local LastPlayerHealth, LastTargetHealth

local function ShowCombatDamage(Actor, Amount, Kind, Height)
    if not View or not Actor or not Amount or Amount < 0.5 then return end
    local OK, Location = pcall(function() return Actor:GetActorLocation() end)
    if not OK or not Location then return end
    -- 빈 칸이 없으면 가장 오래된 숫자를 재사용
    local Slot
    for Index = 1, DamageSlots do
        local Entry = DamagePool[Index]
        if not Entry.Active then Slot = Entry break end
        if not Slot or Entry.Time > Slot.Time then Slot = Entry end
    end
    Slot.Active, Slot.Time = true, 0
    Slot.X, Slot.Y, Slot.Z = Location.x, Location.y, Location.z + (Height or 1.0)
    Slot.Jitter = (math.random() - 0.5) * 50
    local Text = tostring(math.floor(Amount + 0.5))
    UI.SetText(View, Slot.Node, Text)
    UI.SetText(View, Slot.Shadow, Text)
    SetColor(Slot.Node, DamageColors[Kind] or DamageColors.Enemy)
    UI.SetVisible(View, Slot.Node, false)
    UI.SetVisible(View, Slot.Shadow, false)
end

local function UpdateCombatText(DeltaTime)
    for Index = 1, DamageSlots do
        local Slot = DamagePool[Index]
        if Slot.Active then
            Slot.Time = Slot.Time + math.max(0, DeltaTime or 0)
            local P = Slot.Time / DamageLife
            local X, Y
            if P < 1 then X, Y = UI.ProjectWorld(Vector.new(Slot.X, Slot.Y, Slot.Z)) end
            if not X then
                if P >= 1 then Slot.Active = false end
                UI.SetVisible(View, Slot.Node, false)
                UI.SetVisible(View, Slot.Shadow, false)
            else
                local Rise = DamageRise * (1 - (1 - P) * (1 - P))
                local Left, Top = X + Slot.Jitter - DamageBoxWidth / 2, Y - Rise - 20
                local Opacity = P < 0.6 and 1 or 1 - (P - 0.6) / 0.4
                UI.SetPosition(View, Slot.Shadow, Left + 2, Top + 2)
                UI.SetPosition(View, Slot.Node, Left, Top)
                UI.SetOpacity(View, Slot.Shadow, Opacity * 0.8)
                UI.SetOpacity(View, Slot.Node, Opacity)
                UI.SetVisible(View, Slot.Node, true)
                UI.SetVisible(View, Slot.Shadow, true)
            end
        end
    end
end

local function ResetCombatText()
    for Index = 1, DamageSlots do
        DamagePool[Index] = { Node = "Dmg" .. Index, Shadow = "DmgShadow" .. Index, Active = false, Time = 0 }
        if View then
            UI.SetVisible(View, "Dmg" .. Index, false)
            UI.SetVisible(View, "DmgShadow" .. Index, false)
        end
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
    -- 플레이어가 받은 피해 숫자 (처음 연결할 때는 표시하지 않음)
    { Attribute = "Health", Render = function(Current, _, Immediate)
        if not Immediate and LastPlayerHealth and Current < LastPlayerHealth then
            ShowCombatDamage(World.GetPlayerPawn(), LastPlayerHealth - Current, "Player", 0.9)
        end
        LastPlayerHealth = Current
    end },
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
    if NeedsRebind then
        NeedsRebind = false
        Disconnect(PlayerBinding)
        PlayerBinding = nil
    end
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
            -- 보스가 받은 피해 숫자. 필드 망령은 OssuaryWraithCombat.lua가 World.ShowCombatDamage로 직접 알림
            if IsBoss and not Immediate and LastTargetHealth and Current < LastTargetHealth then
                ShowCombatDamage(Target, LastTargetHealth - Current, "Enemy", 1.2)
            end
            LastTargetHealth = Current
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
    -- 스킬 안내 첫 줄 위치 (필드는 미니맵·목표 아래)
    GuideTop = IsBoss and 40 or 300
    GlyphNodes = { SwapWeapon = "WeaponKey" }
    StaminaNodes = { "StaminaBarBase", "StaminaBar", "StaminaBarTrim", "StaminaBarEdge" }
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
    World.ShowCombatDamage = ShowCombatDamage
    World.RefreshCombatHUDPlayer = InvalidatePlayerBinding
    -- Inventory, ability and input owners deliver their current values here when they change.
    World.SetCombatHUDPotionCount = SetPotionCount
    World.SetCombatHUDSkillCooldown = SetSkillCooldown
    World.SetCombatHUDInputGlyph = SetInputGlyph
    SetInputGlyph("SwapWeapon", "UI/Sprites/inputs/key_b.masset")
    ResetPlayerWidgets()
    SetVisible({ "WeaponHammerHighlight", "WeaponSwordHighlight", "WeaponKey" }, false)
    SetHunterVisible(false)
    if IsBoss then
        RefreshBossTarget()
    else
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
    SetVisible(BleedNodes, false)
    ResetCombatText()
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
        RefreshBleed(Pawn, DeltaTime)
        UpdateCombatText(DeltaTime)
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
    if World.ShowCombatDamage == ShowCombatDamage then World.ShowCombatDamage = nil end
    if World.SetCombatHUDPotionCount == SetPotionCount then World.SetCombatHUDPotionCount = nil end
    if World.RefreshCombatHUDPlayer == InvalidatePlayerBinding then World.RefreshCombatHUDPlayer = nil end
    if World.SetCombatHUDSkillCooldown == SetSkillCooldown then World.SetCombatHUDSkillCooldown = nil end
    if World.SetCombatHUDInputGlyph == SetInputGlyph then World.SetCombatHUDInputGlyph = nil end
    if World.OnOssuaryEncounterChanged == RefreshObjective then World.OnOssuaryEncounterChanged = nil end
    if View then
        UI.Remove(View)
    end
end
