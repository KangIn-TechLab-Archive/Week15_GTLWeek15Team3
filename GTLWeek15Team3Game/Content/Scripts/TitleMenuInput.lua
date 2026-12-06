local View = "UI/TitleMenu.masset"
local List = "MainMenu"
local Field = "Maps/Field.masset"
local StartKey = "TitleMenu.StartField"
local InitialItem = 1
local InputCaptured = false
local MenuShown = false
local FinishStart = false
-- 메뉴 항목을 옮길 때 짧은 "띡" 소리
local MoveSound = "Audio/UI/MenuMove.wav"
-- 타이틀 메뉴 음악은 항목을 고르면 끊고, 필드 음악은 Field 단계 동안 반복. 이 스크립트는 필드 맵에만 있어 맵을 떠나면 EndPlay에서 끊김
local TitleTheme, TitleThemeVolume = "Audio/TitleTheme.mp3", 0.8
local FieldTheme, FieldThemeVolume = "Audio/FieldTheme.mp3", 0.7
local Music   -- "Title", "Field" 또는 nil
local FieldStartDelay = 0.3   -- 인트로가 끝나는 프레임에 FieldIntro.lua가 부르는 StopMusic과 겹치지 않도록 잠깐 뒤 재생
local FieldSeconds = 0

local function PlayTheme(Name, Path, Volume)
    local Ok, Played = pcall(Audio.PlayMusic, Path, Volume, true)
    Music = Ok and Played and Name or nil
    if not Music then print("[TitleMenu] Failed to play " .. Path) end
end

local function StopTheme()
    if Music then
        Audio.StopMusic()
        Music = nil
    end
end

local function UpdateFieldMusic(DeltaTime)
    local Phase = World.GetProjectPhase and World.GetProjectPhase()
    FieldSeconds = Phase == "Field" and FieldSeconds + (DeltaTime or 0) or 0
    if Phase == "Field" then
        if Music ~= "Field" and FieldSeconds >= FieldStartDelay then PlayTheme("Field", FieldTheme, FieldThemeVolume) end
    elseif Music == "Field" then
        -- 사망 시에는 CombatHUD.lua가 같은 음악 채널에 YOU DIED를 틀어 교체하므로 멈추지 않음
        if Phase == "Defeated" then Music = nil else StopTheme() end
    end
end

local PhysicalKeys = {
    { Action = "Up", Key = Key.W },
    { Action = "Up", Key = Key.Up },
    { Action = "Up", Key = Key.GamepadUp },
    { Action = "Down", Key = Key.S },
    { Action = "Down", Key = Key.Down },
    { Action = "Down", Key = Key.GamepadDown },
    { Action = "Confirm", Key = Key.Space },
    { Action = "Confirm", Key = Key.Enter },
    { Action = "Confirm", Key = Key.GamepadA },
    { Action = "Cancel", Key = Key.Backspace },
    { Action = "Cancel", Key = Key.Escape },
    { Action = "Cancel", Key = Key.GamepadB },
}

local function HandleAction(Action)
    if Action == "Up" then
        UI.ListPrevious(View, List)
        Audio.PlaySound(MoveSound, 0.6)
    elseif Action == "Down" then
        UI.ListNext(View, List)
        Audio.PlaySound(MoveSound, 0.6)
    elseif Action == "Cancel" then
        UI.ListSelect(View, List, InitialItem)
    elseif Action == "Confirm" then
        local _, Item = UI.ListConfirm(View, List)
        if Item == "NEW GAME" or Item == "QUIT GAME" then StopTheme() end
        if Item == "NEW GAME" then
            if World.RequestLevelTransitionWithLoadingScreen(Field, nil, "UI/LoadingScreen.masset") then
                World.FieldNewGamePending = true
                World.SetSessionValue(StartKey, "Pending")
            end
        elseif Item == "QUIT GAME" then
            World.EndPlay()
        end
    end
end

function BeginPlay()
    local Phase = World.GetSessionValue(StartKey)
    if Phase == "Playing" then return end
    if Phase == "Pending" and not World.FieldNewGamePending then
        if not World.GetLastLevelTransitionError() then
            FinishStart = true
            return
        end
        World.SetSessionValue(StartKey, "")
    end

    UI.SetDesignHeight(900)
    MenuShown = UI.Show(View, 20)
    if not MenuShown then return end
    UI.ListSetItems(View, List, { "NEW GAME", "QUIT GAME" })
    UI.ListSelect(View, List, InitialItem)
    InputCaptured = UI.SetMenuInputEnabled(true)
    PlayTheme("Title", TitleTheme, TitleThemeVolume)
end

function Tick(DeltaTime)
    UpdateFieldMusic(DeltaTime)
    if FinishStart then
        if World.GetProjectPhase and World.GetProjectPhase() and not World.NotifyFieldNewGameReady() then
            return
        end
        -- Commit after the destination starts ticking so a failed load can restore the title.
        World.SetSessionValue("Ossuary.BossDoorKills", "")
        World.SetSessionValue("Ossuary.BossIntroSeen", "")
        World.SetSessionValue("Ossuary.BossReturnPending", "")
        World.SetSessionValue("Ossuary.ClearTime", "")
        World.SetSessionValue("Ossuary.FieldSeconds", "")
        World.SetSessionValue(StartKey, "Playing")
        FinishStart = false
    end
    if not MenuShown or not UI.IsShown(View) then return end
    if not InputCaptured then InputCaptured = UI.SetMenuInputEnabled(true) end
    if World.FieldNewGamePending then
        if not World.GetLastLevelTransitionError() then return end
        World.FieldNewGamePending = nil
        World.SetSessionValue(StartKey, "")
        if not Music then PlayTheme("Title", TitleTheme, TitleThemeVolume) end   -- 불러오기에 실패해 타이틀로 돌아옴
    end
    for _, Binding in ipairs(PhysicalKeys) do
        if Input.WasPressed(Binding.Key) then
            HandleAction(Binding.Action)
            return
        end
    end
end

function EndPlay()
    StopTheme()
    if InputCaptured then UI.SetMenuInputEnabled(false) end
    if MenuShown then UI.Remove(View) end
end
